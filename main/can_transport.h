/*
  can_transport.h - VSCP CAN4VSCP transport for the NXP FRDM-K64F

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#ifndef _CAN_TRANSPORT_H_
#define _CAN_TRANSPORT_H_

#include <stdbool.h>
#include <stdint.h>

#include <vscp.h>

/*!
  Initialize CAN4VSCP on FlexCAN0. The board requires an external CAN
  transceiver between the MCU pins and the CAN bus.
*/
bool
can_transport_init(void);

/*!
  @return true if CAN4VSCP was initialized successfully
*/
bool
can_transport_is_ready(void);

/*!
  Queue a Level I event for transmission.
  @param pev VSCP event
  @param nickname CAN4VSCP source nickname (0xff during nickname discovery)
*/
int
can_transport_send_event(const vscp_event_t *pev, uint8_t nickname);

/*!
  Receive one CAN4VSCP event without blocking.
  @param pev Event to fill
  @param data Eight-byte payload storage owned by the caller
  @return true if a valid CAN4VSCP frame was received
*/
bool
can_transport_receive(vscp_event_t *pev, uint8_t data[8]);

/*!
  Start transmission of the next queued frame when the TX mailbox is free.
*/
void
can_transport_work(void);

#endif
