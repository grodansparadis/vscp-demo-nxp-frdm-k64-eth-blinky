/*
  ethernetif.c - lwIP Ethernet driver for the K64F ENET and the KSZ8081RNB PHY (RMII)

  Uses the NXP MCUXpresso SDK ENET and PHY drivers (BSD-3-Clause), in
  polled mode (no interrupts):

  - the MAC is set up at once and the link is followed from the main loop
    (ethernetif_link_work), with auto-negotiation when the link comes up
  - all multicast frames are accepted (VSCP multicast group)

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#include <stdio.h>
#include <string.h>

#include "fsl_clock.h"
#include "fsl_enet.h"
#include "fsl_phy.h"
#include "fsl_phyksz8081.h"
#include "fsl_port.h"

#include "lwip/etharp.h"
#include "lwip/igmp.h"
#include "lwip/netif.h"
#include "lwip/opt.h"
#include "lwip/pbuf.h"
#include "netif/ethernet.h"

#include "board.h"
#include "ethernetif.h"
#include "vscp-projdefs.h"

#define IFNAME0 'e'
#define IFNAME1 'n'

#define LINK_CHECK_MS   500
#define AUTONEG_TIMEOUT 5000
#define PHY_ADDRESS     0u // KSZ8081RNB on the FRDM-K64F

#define ENET_RXBD_NUM 6
#define ENET_TXBD_NUM 4
#define ENET_BUF_SIZE SDK_SIZEALIGN(ENET_FRAME_MAX_FRAMELEN, ENET_BUFF_ALIGNMENT)

// DMA moves Ethernet frames without the CPU copying each byte. The ENET DMA
// cannot reach SRAM_L, so its descriptors and frame buffers must be in SRAM_U.
#define SRAM_U(var) var __attribute__((section(".sram_u"), aligned(ENET_BUFF_ALIGNMENT)))
SRAM_U(static enet_rx_bd_struct_t s_rx_bd[ENET_RXBD_NUM]);
SRAM_U(static enet_tx_bd_struct_t s_tx_bd[ENET_TXBD_NUM]);
SRAM_U(static uint8_t s_rx_buf[ENET_RXBD_NUM][ENET_BUF_SIZE]);
SRAM_U(static uint8_t s_tx_buf[ENET_TXBD_NUM][ENET_BUF_SIZE]);

static enet_handle_t s_enet;
static phy_handle_t s_phy;
static phy_ksz8081_resource_t s_phy_resource;
static uint8_t s_mac[6];
static uint8_t s_frame[ENET_BUF_SIZE]; // RX/TX copy buffer for chained pbufs

typedef enum { LINK_DOWN, LINK_AUTONEG, LINK_UP } link_state_t;
static link_state_t s_link = LINK_DOWN;
static uint32_t s_link_time;

static status_t
mdio_write(uint8_t phyAddr, uint8_t regAddr, uint16_t data)
{
  // MDIO is the management interface used to configure and query the PHY.
  return ENET_MDIOWrite(ENET, phyAddr, regAddr, data);
}

static status_t
mdio_read(uint8_t phyAddr, uint8_t regAddr, uint16_t *pData)
{
  return ENET_MDIORead(ENET, phyAddr, regAddr, pData);
}

/*
  RMII pins:
    PTA5 RXER, PTA12 RXD1, PTA13 RXD0, PTA14 CRS_DV, PTA15 TXEN,
    PTA16 TXD0, PTA17 TXD1, PTB0 MDIO, PTB1 MDC
  The 50 MHz reference clock comes from the PHY on EXTAL0 (PTA18).
*/
static void
pins_init(void)
{
  CLOCK_EnableClock(kCLOCK_PortA);
  CLOCK_EnableClock(kCLOCK_PortB);

  PORT_SetPinMux(PORTA, 5u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 12u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 13u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 14u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 15u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 16u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 17u, kPORT_MuxAlt4);
  PORT_SetPinMux(PORTA, 18u, kPORT_PinDisabledOrAnalog); // EXTAL0
  PORT_SetPinMux(PORTB, 0u, kPORT_MuxAlt4); // MDIO: open drain with a pull up
  PORTB->PCR[0] |= PORT_PCR_ODE_MASK | PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;
  PORT_SetPinMux(PORTB, 1u, kPORT_MuxAlt4); // MDC

  // RMII reference clock from EXTAL (the 50 MHz clock from the PHY)
  SIM->SOPT2 &= ~SIM_SOPT2_RMIISRC_MASK;
}

static void
low_level_init(struct netif *netif)
{
  enet_config_t config;
  enet_buffer_config_t buffers = {
    .rxBdNumber      = ENET_RXBD_NUM,
    .txBdNumber      = ENET_TXBD_NUM,
    .rxBuffSizeAlign = ENET_BUF_SIZE,
    .txBuffSizeAlign = ENET_BUF_SIZE,
    .rxBdStartAddrAlign = s_rx_bd,
    .txBdStartAddrAlign = s_tx_bd,
    .rxBufferAlign      = &s_rx_buf[0][0],
    .txBufferAlign      = &s_tx_buf[0][0],
    .rxMaintainEnable   = false,
    .txMaintainEnable   = false,
    .txFrameInfo        = NULL,
  };

  pins_init();

  // The SYSMPU blocks non core bus masters (the ENET DMA) by default
  SYSMPU->CESR &= ~SYSMPU_CESR_VLD_MASK;

  ENET_GetDefaultConfig(&config);
  config.miiMode = kENET_RmiiMode;
  if (kStatus_Success != ENET_Init(ENET, &s_enet, &config, &buffers, s_mac, CLOCK_GetFreq(kCLOCK_CoreSysClk))) {
    printf("Ethernet: MAC init failed\n");
  }

  // Accept all multicast frames (the VSCP multicast group)
  ENET->GAUR = 0xffffffffu;
  ENET->GALR = 0xffffffffu;

  ENET_ActiveRead(ENET);

  // KSZ8081: auto-negotiation runs by itself when the link comes up
  s_phy_resource.read  = mdio_read;
  s_phy_resource.write = mdio_write;
  phy_config_t phy_config = {
    .phyAddr  = PHY_ADDRESS,
    .resource = &s_phy_resource,
    .ops      = &phyksz8081_ops,
    .autoNeg  = true,
  };
  if (kStatus_Success != PHY_Init(&s_phy, &phy_config)) {
    printf("Ethernet: no answer from the KSZ8081 PHY\n");
  }
  else {
    printf("Ethernet: KSZ8081 PHY at address %u\n", (unsigned) PHY_ADDRESS);
  }

  netif->hwaddr_len = ETH_HWADDR_LEN;
  memcpy(netif->hwaddr, s_mac, 6);
  netif->mtu   = 1500;
  netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_IGMP;
}

static err_t
low_level_output(struct netif *netif, struct pbuf *p)
{
  const uint8_t *data;
  uint16_t len = p->tot_len;

  if (LINK_UP != s_link) {
    return ERR_IF;
  }
  if (len > sizeof(s_frame)) {
    return ERR_BUF;
  }

  // lwIP packets can be chains of pbufs; ENET needs one contiguous frame.
  if (NULL == p->next) {
    data = p->payload;
  }
  else {
    pbuf_copy_partial(p, s_frame, len, 0);
    data = s_frame;
  }

  // The descriptor ring can be full when frames go out back to back
  for (int i = 0; i < 3; i++) {
    status_t status = ENET_SendFrame(ENET, &s_enet, data, len, 0, false, NULL);
    if (kStatus_Success == status) {
      return ERR_OK;
    }
    if (kStatus_ENET_TxFrameBusy != status) {
      break;
    }
  }
  return ERR_USE;
}

static struct pbuf *
low_level_input(struct netif *netif)
{
  uint32_t len = 0;
  status_t status = ENET_GetRxFrameSize(&s_enet, &len, 0);

  if (kStatus_ENET_RxFrameEmpty == status) {
    return NULL;
  }
  if (kStatus_Success != status) {
    ENET_ReadFrame(ENET, &s_enet, NULL, 0, 0, NULL); // Drop the bad frame
    return NULL;
  }

  // A pbuf is lwIP's packet buffer. On failure, consume the hardware frame
  // anyway so the receive descriptor can be reused.
  struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t) len, PBUF_POOL);
  if (NULL == p) {
    ENET_ReadFrame(ENET, &s_enet, NULL, 0, 0, NULL); // No pbuf free: drop it
    return NULL;
  }

  if (NULL == p->next) {
    ENET_ReadFrame(ENET, &s_enet, p->payload, len, 0, NULL);
  }
  else {
    ENET_ReadFrame(ENET, &s_enet, s_frame, len, 0, NULL);
    pbuf_take(p, s_frame, (u16_t) len);
  }
  return p;
}

void
ethernetif_input(struct netif *netif)
{
  struct pbuf *p;
  // All received frames
  while ((LINK_UP == s_link) && (NULL != (p = low_level_input(netif)))) {
    // On success lwIP owns the pbuf; on error this driver must free it.
    if (ERR_OK != netif->input(p, netif)) {
      pbuf_free(p);
    }
  }
}

// IGMP: all multicast frames are accepted (GAUR/GALR), nothing to set
static err_t
igmp_mac_filter(struct netif *netif, const ip4_addr_t *group, enum netif_mac_filter_action action)
{
  return ERR_OK;
}

err_t
ethernetif_init(struct netif *netif)
{
  netif->hostname   = "vscp-blinky";
  netif->name[0]    = IFNAME0;
  netif->name[1]    = IFNAME1;
  netif->output     = etharp_output;
  netif->linkoutput = low_level_output;
  netif_set_igmp_mac_filter(netif, igmp_mac_filter);
  low_level_init(netif);
  return ERR_OK;
}

void
ethernetif_set_mac(const uint8_t *mac)
{
  memcpy(s_mac, mac, 6);
}

/*
  Follow the Ethernet link without blocking the main loop. The PHY negotiates
  speed and duplex with its peer; the MAC must then use those same settings.
*/
void
ethernetif_link_work(struct netif *netif)
{
  bool up = false;

  if ((LINK_AUTONEG != s_link) && ((board_millis() - s_link_time) < LINK_CHECK_MS)) {
    return;
  }

  switch (s_link) {

    case LINK_DOWN:
      s_link_time = board_millis();
      if ((kStatus_Success == PHY_GetLinkStatus(&s_phy, &up)) && up) {
        s_link = LINK_AUTONEG;
      }
      break;

    case LINK_AUTONEG: {
      bool done = false;
      if ((kStatus_Success != PHY_GetAutoNegotiationStatus(&s_phy, &done)) || !done) {
        if ((board_millis() - s_link_time) > AUTONEG_TIMEOUT) {
          s_link = LINK_DOWN; // Try again
        }
        break;
      }
      phy_speed_t speed   = kPHY_Speed100M;
      phy_duplex_t duplex = kPHY_FullDuplex;
      PHY_GetLinkSpeedDuplex(&s_phy, &speed, &duplex);
      ENET_SetMII(ENET,
                  (kPHY_Speed100M == speed) ? kENET_MiiSpeed100M : kENET_MiiSpeed10M,
                  (kPHY_FullDuplex == duplex) ? kENET_MiiFullDuplex : kENET_MiiHalfDuplex);
      s_link      = LINK_UP;
      s_link_time = board_millis();
      printf("Ethernet link up, %s Mbit/s %s duplex\n",
             (kPHY_Speed100M == speed) ? "100" : "10",
             (kPHY_FullDuplex == duplex) ? "full" : "half");
      netif_set_link_up(netif);
      break;
    }

    case LINK_UP:
      s_link_time = board_millis();
      if ((kStatus_Success == PHY_GetLinkStatus(&s_phy, &up)) && !up) {
        printf("Ethernet link down\n");
        s_link = LINK_DOWN;
        netif_set_link_down(netif);
      }
      break;
  }
}

bool
ethernetif_link_up(void)
{
  return LINK_UP == s_link;
}
