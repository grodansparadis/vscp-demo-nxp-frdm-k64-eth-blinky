/*
  board.c - NXP FRDM-K64F: clocks, LEDs, button, log port

  The clock setup follows the BOARD_BootClockRUN configuration of the NXP
  MCUXpresso SDK for the FRDM-K64F (BSD-3-Clause):

  50 MHz from the Ethernet PHY on EXTAL0:
    PLL = 50 / 20 * 48 = 120 MHz (MCG PEE)
    Core 120 MHz, bus 60 MHz, FlexBus 40 MHz, flash 24 MHz

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#include <stdio.h>
#include <string.h>

#include "fsl_clock.h"
#include "fsl_gpio.h"
#include "fsl_port.h"
#include "fsl_smc.h"

#include "board.h"

#define LED_RED_GPIO    GPIOB // The Blinky LED
#define LED_RED_PORT    PORTB
#define LED_RED_PIN     22u
#define LED_GREEN_GPIO  GPIOE // The network LED
#define LED_GREEN_PORT  PORTE
#define LED_GREEN_PIN   26u
#define LED_BLUE_GPIO   GPIOB // Not used (off)
#define LED_BLUE_PORT   PORTB
#define LED_BLUE_PIN    21u
#define BUTTON_SW2_GPIO GPIOC // The Blinky button
#define BUTTON_SW2_PORT PORTC
#define BUTTON_SW2_PIN  6u
#define BUTTON_SW3_GPIO GPIOA // Also the Blinky button (the NMI pin, remuxed)
#define BUTTON_SW3_PORT PORTA
#define BUTTON_SW3_PIN  4u

// SysTick updates this in an interrupt while the main loop reads it.
static volatile uint32_t s_ms;

void
SysTick_Handler(void)
{
  s_ms++;
}

uint32_t
board_millis(void)
{
  return s_ms;
}

// BOARD_BootClockRUN from the NXP clock_config.c for the FRDM-K64F
static void
clock_init(void)
{
  const mcg_pll_config_t pll0Config = {
    .enableMode = 0u,    // MCGPLLCLK in RUN only
    .prdiv      = 0x13u, // PLL reference divider: / 20
    .vdiv       = 0x18u, // VCO divider: x 48
  };
  const sim_clock_config_t simConfig = {
    .pllFllSel = 1u,         // PLLFLL select: MCGPLLCLK
    .er32kSrc  = 2u,         // OSC32KSEL: RTC32KCLK
    .clkdiv1   = 0x1240000u, // OUTDIV1 /1, OUTDIV2 /2, OUTDIV3 /3, OUTDIV4 /5
  };
  const osc_config_t oscConfig = {
    .freq        = 50000000u, // 50 MHz from the Ethernet PHY
    .capLoad     = 0u,
    .workMode    = kOSC_ModeExt,
    .oscerConfig = { .enableMode = kOSC_ErClkEnable },
  };

  // Set safe dividers before switching clock sources, then switch to the PLL.
  CLOCK_SetSimSafeDivs();
  CLOCK_InitOsc0(&oscConfig);
  CLOCK_SetXtal0Freq(oscConfig.freq);
  CLOCK_SetInternalRefClkConfig(kMCG_IrclkEnable, kMCG_IrcSlow, 0u);
  // FLL external reference divider
  MCG->C1 = (uint8_t) ((MCG->C1 & ~MCG_C1_FRDIV_MASK) | MCG_C1_FRDIV(0u));
  CLOCK_BootToPeeMode(kMCG_OscselOsc, kMCG_PllClkSelPll0, &pll0Config);
  CLOCK_SetSimConfig(&simConfig);
  SystemCoreClock = 120000000u;
}

// UART0 on PTB16 (RX) / PTB17 (TX), the OpenSDA serial port
static void
log_init(void)
{
  CLOCK_EnableClock(kCLOCK_PortB);
  PORT_SetPinMux(PORTB, 16u, kPORT_MuxAlt3);
  PORT_SetPinMux(PORTB, 17u, kPORT_MuxAlt3);
  CLOCK_EnableClock(kCLOCK_Uart0);

  // UART0 runs on the system clock; baud rate = clock / (16 * (SBR + BRFA/32))
  uint32_t clk  = CLOCK_GetFreq(kCLOCK_CoreSysClk);
  uint16_t sbr  = (uint16_t) (clk / (16u * 115200u));
  uint8_t  brfa = (uint8_t) ((2u * clk / 115200u - 32u * (uint32_t) sbr) & 0x1fu);
  UART0->BDH = (uint8_t) ((sbr >> 8) & 0x1fu);
  UART0->BDL = (uint8_t) sbr;
  UART0->C4  = (uint8_t) ((UART0->C4 & ~UART_C4_BRFA_MASK) | UART_C4_BRFA(brfa));
  UART0->C2  = UART_C2_TE_MASK | UART_C2_RE_MASK;
}

// Called by printf (syscalls.c)
void
board_log_putc(char c)
{
  if ('\n' == c) {
    board_log_putc('\r');
  }
  // Wait until the UART can accept another byte; printf is therefore blocking.
  while (!(UART0->S1 & UART_S1_TDRE_MASK)) {
  }
  UART0->D = (uint8_t) c;
}

void
board_init(void)
{
  const gpio_pin_config_t led_off = { kGPIO_DigitalOutput, !BLINKY_LED_ACTIVE_HIGH };
  const gpio_pin_config_t input   = { kGPIO_DigitalInput, 0 };

  clock_init();
  log_init();
  SysTick_Config(SystemCoreClock / 1000u); // 1 ms tick

  CLOCK_EnableClock(kCLOCK_PortA);
  CLOCK_EnableClock(kCLOCK_PortB);
  CLOCK_EnableClock(kCLOCK_PortC);
  CLOCK_EnableClock(kCLOCK_PortE);

  // The RGB LED (active low)
  PORT_SetPinMux(LED_RED_PORT, LED_RED_PIN, kPORT_MuxAsGpio);
  PORT_SetPinMux(LED_GREEN_PORT, LED_GREEN_PIN, kPORT_MuxAsGpio);
  PORT_SetPinMux(LED_BLUE_PORT, LED_BLUE_PIN, kPORT_MuxAsGpio);
  GPIO_PinInit(LED_RED_GPIO, LED_RED_PIN, &led_off);
  GPIO_PinInit(LED_GREEN_GPIO, LED_GREEN_PIN, &led_off);
  GPIO_PinInit(LED_BLUE_GPIO, LED_BLUE_PIN, &led_off);

  // SW2 (pressed = low, internal pull up)
  PORT_SetPinMux(BUTTON_SW2_PORT, BUTTON_SW2_PIN, kPORT_MuxAsGpio);
  BUTTON_SW2_PORT->PCR[BUTTON_SW2_PIN] |= PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;
  GPIO_PinInit(BUTTON_SW2_GPIO, BUTTON_SW2_PIN, &input);

  /*
    SW3 (pressed = low, internal pull up). PTA4 is the NMI pin out of reset:
    without this, pressing SW3 gives a non-maskable interrupt and the
    default handler hangs the firmware.
  */
  PORT_SetPinMux(BUTTON_SW3_PORT, BUTTON_SW3_PIN, kPORT_MuxAsGpio);
  BUTTON_SW3_PORT->PCR[BUTTON_SW3_PIN] |= PORT_PCR_PE_MASK | PORT_PCR_PS_MASK;
  GPIO_PinInit(BUTTON_SW3_GPIO, BUTTON_SW3_PIN, &input);
}

void
board_can_init(void)
{
  // CAN0 on the FRDM-K64F headers: PTB18 (TX) and PTB19 (RX), ALT2.
  PORT_SetPinMux(PORTB, 18u, kPORT_MuxAlt2);
  PORT_SetPinMux(PORTB, 19u, kPORT_MuxAlt2);
}

static void
led(GPIO_Type *gpio, uint32_t pin, bool on)
{
  GPIO_PinWrite(gpio, pin, (on == BLINKY_LED_ACTIVE_HIGH) ? 1u : 0u);
}

void
board_led_stat1(bool on)
{
  led(LED_RED_GPIO, LED_RED_PIN, on);
}

void
board_led_stat2(bool on)
{
  led(LED_GREEN_GPIO, LED_GREEN_PIN, on);
}

bool
board_button(void)
{
  // SW2 or SW3, both are the Blinky button (pressed = low)
  bool sw2 = (0u != GPIO_PinRead(BUTTON_SW2_GPIO, BUTTON_SW2_PIN)) == BLINKY_BUTTON_PRESSED_HIGH;
  bool sw3 = (0u != GPIO_PinRead(BUTTON_SW3_GPIO, BUTTON_SW3_PIN)) == BLINKY_BUTTON_PRESSED_HIGH;
  return sw2 || sw3;
}

void
board_unique_id(uint8_t id[12])
{
  uint32_t v[3] = { SIM->UIDMH ^ SIM->UIDH, SIM->UIDML, SIM->UIDL };
  memcpy(id, v, 12);
}

void
board_restart(void)
{
  NVIC_SystemReset();
}

// ****************************************************************************
//                        Exception handlers
// ****************************************************************************

// A press of SW3 before PTA4 is muxed away from NMI at start ends up here
void
NMI_Handler(void)
{
}

void
HardFault_Handler(void)
{
  printf("HardFault\n");
  for (;;) {
  }
}
