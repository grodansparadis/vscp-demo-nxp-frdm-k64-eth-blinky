/*
  board.h - NXP FRDM-K64F: clocks, LEDs, button, log port

  MK64FN1M0VLL12, 50 MHz clock from the Ethernet PHY, 120 MHz system clock.
  Red LED (RGB)      PTB22  The Blinky LED (active low)
  Green LED (RGB)    PTE26  Network: blinks without an address, on with one (active low)
  Blue LED (RGB)     PTB21  Not used
  SW2 button         PTC6   The Blinky button (pressed = low)
  SW3 button         PTA4   Also the Blinky button (the NMI pin, remuxed to GPIO)
  CAN0               PTB18 TX, PTB19 RX (ALT2; external CAN transceiver required)
  OpenSDA (UART0)    PTB16 RX, PTB17 TX, 115200 8N1, log output
  Ethernet           KSZ8081RNB PHY, RMII, 50 MHz from the PHY on EXTAL0

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#ifndef _BOARD_H_
#define _BOARD_H_

#include <stdbool.h>
#include <stdint.h>

#ifndef BLINKY_LED_ACTIVE_HIGH
#define BLINKY_LED_ACTIVE_HIGH 0 // The RGB LED is active low
#endif
#ifndef BLINKY_BUTTON_PRESSED_HIGH
#define BLINKY_BUTTON_PRESSED_HIGH 0 // SW2 reads low when pressed
#endif

/*!
  System clock (120 MHz from the 50 MHz PHY clock), SysTick (1 ms),
  GPIO, log port.
*/
void
board_init(void);

/*!
  Configure the CAN0 pins on the FRDM-K64F headers.
*/
void
board_can_init(void);

void
board_led_stat1(bool on); // The Blinky LED (red)
void
board_led_stat2(bool on); // The network LED (green)

/*!
  @return true when the SW2 or SW3 button is pressed
*/
bool
board_button(void);

/*!
  Unique id of the chip (96 bits)
*/
void
board_unique_id(uint8_t id[12]);

/*!
  Restart the board
*/
void
board_restart(void);

/*!
  @return Milliseconds since the start (SysTick)
*/
uint32_t
board_millis(void);

#endif
