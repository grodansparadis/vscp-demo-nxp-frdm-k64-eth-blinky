/*
  can_transport.c - VSCP CAN4VSCP on the K64F FlexCAN0 controller

  CAN4VSCP uses 125 kbit/s extended CAN data frames. The FRDM-K64F requires
  an external CAN transceiver between the MCU pins and the CAN bus.

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "fsl_clock.h"
#include "fsl_flexcan.h"

#include "board.h"
#include "can_transport.h"
#include "vscp-projdefs.h"

#define CAN_RX_MB          0u
#define CAN_TX_MB          1u
#define CAN_TX_QUEUE_LEN   16u
#define CAN4VSCP_MAX_CLASS 512u

static bool s_ready;
static bool s_overflow_reported;
// This ring leaves one slot empty to distinguish full from empty. Both
// enqueue and dequeue run in the main loop, not in an interrupt.
static flexcan_frame_t s_tx_queue[CAN_TX_QUEUE_LEN];
static uint8_t s_tx_head;
static uint8_t s_tx_tail;

bool
can_transport_init(void)
{
#if BLINKY_ENABLE_CAN
  board_can_init();
  CLOCK_EnableClock(kCLOCK_Flexcan0);

  flexcan_config_t config;
  FLEXCAN_GetDefaultConfig(&config);
  // The board's external 50 MHz reference supplies the CAN bit-timing clock.
  config.clkSrc               = kFLEXCAN_ClkSrc0;
  config.bitRate              = 125000u;
  config.disableSelfReception = true;
  FLEXCAN_Init(CAN0, &config, CLOCK_GetFreq(kCLOCK_Osc0ErClk));

  // Mailboxes are hardware frame buffers. A zero mask accepts all IDs;
  // the receive function still checks the frame format and type.
  FLEXCAN_SetRxMbGlobalMask(CAN0, 0u);

  flexcan_rx_mb_config_t rx_config = {
    .id     = FLEXCAN_ID_EXT(0u),
    .format = kFLEXCAN_FrameFormatExtend,
    .type   = kFLEXCAN_FrameTypeData,
  };
  FLEXCAN_SetRxMbConfig(CAN0, CAN_RX_MB, &rx_config, true);
  FLEXCAN_SetTxMbConfig(CAN0, CAN_TX_MB, true);

  s_tx_head = 0;
  s_tx_tail = 0;
  s_overflow_reported = false;
  s_ready   = true;
  printf("CAN4VSCP: CAN0 at 125 kbit/s (PTB18/PTB19)\n");
#endif
  return s_ready;
}

bool
can_transport_is_ready(void)
{
  return s_ready;
}

static void
frame_set_data(flexcan_frame_t *frame, const uint8_t *data, uint8_t size)
{
  // The SDK exposes payload bytes as individual fields rather than an array.
  if (size > 0u) {
    frame->dataByte0 = data[0];
  }
  if (size > 1u) {
    frame->dataByte1 = data[1];
  }
  if (size > 2u) {
    frame->dataByte2 = data[2];
  }
  if (size > 3u) {
    frame->dataByte3 = data[3];
  }
  if (size > 4u) {
    frame->dataByte4 = data[4];
  }
  if (size > 5u) {
    frame->dataByte5 = data[5];
  }
  if (size > 6u) {
    frame->dataByte6 = data[6];
  }
  if (size > 7u) {
    frame->dataByte7 = data[7];
  }
}

static void
frame_get_data(const flexcan_frame_t *frame, uint8_t *data, uint8_t size)
{
  if (size > 0u) {
    data[0] = frame->dataByte0;
  }
  if (size > 1u) {
    data[1] = frame->dataByte1;
  }
  if (size > 2u) {
    data[2] = frame->dataByte2;
  }
  if (size > 3u) {
    data[3] = frame->dataByte3;
  }
  if (size > 4u) {
    data[4] = frame->dataByte4;
  }
  if (size > 5u) {
    data[5] = frame->dataByte5;
  }
  if (size > 6u) {
    data[6] = frame->dataByte6;
  }
  if (size > 7u) {
    data[7] = frame->dataByte7;
  }
}

int
can_transport_send_event(const vscp_event_t *pev, uint8_t nickname)
{
  if ((NULL == pev) || ((0u != pev->sizeData) && (NULL == pev->pdata))) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  if (!s_ready) {
    return VSCP_ERROR_INIT_MISSING;
  }
  if ((pev->vscp_class >= CAN4VSCP_MAX_CLASS) || (pev->sizeData > 8u)) {
    return VSCP_ERROR_PARAMETER;
  }

  // Advance modulo the array length; catching the tail means the queue is full.
  uint8_t next = (uint8_t) ((s_tx_head + 1u) % CAN_TX_QUEUE_LEN);
  if (next == s_tx_tail) {
    if (!s_overflow_reported) {
      printf("CAN4VSCP: transmit queue full; frame dropped\n");
      s_overflow_reported = true;
    }
    return VSCP_ERROR_FIFO_FULL;
  }

  flexcan_frame_t frame = { 0 };
  // Extended ID: priority [28:26], hard-coded flag [25], class [24:16],
  // type [15:8], nickname [7:0]. The payload contains at most eight bytes.
  uint32_t id = (((uint32_t) (pev->head >> 5u) & 0x07u) << 26u) |
                ((pev->head & VSCP_HEADER_HARD_CODED) ? (1u << 25u) : 0u) |
                (((uint32_t) pev->vscp_class & 0x01ffu) << 16u) |
                ((uint32_t) pev->vscp_type << 8u) | nickname;
  frame.id     = FLEXCAN_ID_EXT(id);
  frame.format = kFLEXCAN_FrameFormatExtend;
  frame.type   = kFLEXCAN_FrameTypeData;
  frame.length = pev->sizeData;
  if (0u != pev->sizeData) {
    frame_set_data(&frame, pev->pdata, pev->sizeData);
  }

  s_tx_queue[s_tx_head] = frame;
  s_tx_head             = next;
  return VSCP_ERROR_SUCCESS;
}

bool
can_transport_receive(vscp_event_t *pev, uint8_t data[8])
{
  if ((NULL == pev) || (NULL == data) || !s_ready) {
    return false;
  }

  flexcan_frame_t frame;
  status_t status = FLEXCAN_ReadRxMb(CAN0, CAN_RX_MB, &frame);
  // An overflow still supplies a frame, although an earlier frame was lost.
  if ((kStatus_Success != status) && (kStatus_FLEXCAN_RxOverflow != status)) {
    return false;
  }
  if ((kFLEXCAN_FrameFormatExtend != frame.format) || (kFLEXCAN_FrameTypeData != frame.type) ||
      (frame.length > 8u)) {
    return false;
  }

  // Unpack the ID back into an event. data belongs to the caller, so the
  // event must be processed before that storage goes out of scope.
  memset(pev, 0, sizeof(*pev));
  uint32_t id   = frame.id & 0x1fffffffu;
  pev->head     = (uint8_t) (((id >> 26u) & 0x07u) << 5u);
  pev->head    |= (id & (1u << 25u)) ? VSCP_HEADER_HARD_CODED : 0u;
  pev->vscp_class = (uint16_t) ((id >> 16u) & 0x01ffu);
  pev->vscp_type  = (uint16_t) ((id >> 8u) & 0xffu);
  pev->GUID[15]   = (uint8_t) id;
  pev->year       = 0xffffu;
  pev->month      = 0xffu;
  pev->sizeData   = (uint8_t) frame.length;
  pev->pdata      = data;
  frame_get_data(&frame, data, pev->sizeData);
  return true;
}

void
can_transport_work(void)
{
  if (!s_ready || (s_tx_head == s_tx_tail)) {
    return;
  }

  // A busy mailbox leaves the frame queued for a later main-loop iteration.
  if (kStatus_Success == FLEXCAN_WriteTxMb(CAN0, CAN_TX_MB, &s_tx_queue[s_tx_tail])) {
    s_tx_tail = (uint8_t) ((s_tx_tail + 1u) % CAN_TX_QUEUE_LEN);
    s_overflow_reported = false;
  }
}
