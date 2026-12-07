# VSCP Blinky demo for NXP FRDM-K64F

Last updated: 2026-12-07

This project is a VSCP Blinky node for the NXP FRDM-K64F (MK64FN1M0VLL12)
with Ethernet. It runs as a Level II node over Ethernet and can optionally
enable a Level I CAN4VSCP node. Both share the Blinky application, registers,
and decision matrix. The project demonstrates a button, LED, millisecond
counter, persistent registers, and multiple transports. It uses the VSCP
firmware and the Blinky
[Module Description File (MDF)](https://eurosource.se/blinky0.json).

- [Hardware](#hardware)
- [Firmware overview](#firmware-overview)
- [Transports](#transports)
- [Blinky behavior](#blinky-behavior)
- [Registers](#registers)
- [Build and flash](#build-and-flash)
- [Configuration](#configuration)
- [Connect to the node](#connect-to-the-node)

## Hardware

The board uses the 50 MHz reference clock provided by its Ethernet PHY. The
firmware configures the MK64F for a 120 MHz system clock.

| Function | FRDM-K64F connection | Behavior |
| --- | --- | --- |
| Ethernet | KSZ8081RNB PHY, RMII | PHY supplies the 50 MHz clock on EXTAL0 |
| Blinky LED | Red RGB LED, PTB22 | On/off or blinking |
| Network LED | Green RGB LED, PTE26 | Blinks without an IP address; stays on when the address is set |
| Button | SW2, PTC6 | Active low |
| Button | SW3, PTA4 | Active low; PTA4 is the NMI pin out of reset and is remuxed to GPIO during initialization |
| CAN0 | PTB18 TX, PTB19 RX (ALT2) | External CAN transceiver required |
| Log | UART0, PTB16/PTB17 | OpenSDA serial port, 115200 baud, 8N1 |
| Persistent registers | Program flash, `0x000FF000` | Last 4 KB sector |

Both buttons are treated as one logical input. The button is polled every
10 ms, and a state change is accepted after three consecutive matching
samples. SW3 is remuxed from its reset NMI function to GPIO during board
initialization.

The board-level LED and button functionality is available without an Ethernet
link. IP transports start after the node obtains an IP address; CAN4VSCP is
independent of the Ethernet link.

### CAN transceiver connection

The FRDM-K64F has no onboard CAN transceiver. For example, connect a
3.3 V-powered transceiver with 3.3 V-compatible logic as follows:

```text
 FRDM-K64F                   CAN transceiver                CAN bus
 +-------------------+      +----------------+
 | PTB18  CAN0_TX    |----->| TXD       CANH |----+=================+---- CANH
 | PTB19  CAN0_RX    |<-----| RXD            |    |                 |
 | 3.3 V             |------| VCC            |  [120 ohm]        [120 ohm]
 | GND               |--+---| GND       CANL |----+=================+---- CANL
 +-------------------+  |   +----------------+
                        +----------------------------------------------- GND
```

Connect the transceiver's enable, standby, and other pins as required by its
datasheet. The two 120-ohm resistors are across CANH and CANL at the two
physical ends of the bus, not at every node. The diagram shows this node at
one end; omit its resistor if it is in the middle or if termination is already
present there. Share ground with the other nodes, and never connect MCU pins
directly to CANH or CANL.

## Firmware overview

The firmware runs without an RTOS:

1. `board_init()` configures the clocks, SysTick, LEDs, buttons, and UART log.
2. `network_init()` starts lwIP and configures DHCP or the selected static
   address.
3. The main loop processes Ethernet input and lwIP timers, runs active
   transports, and calls the VSCP core.
4. The Level II context handles Ethernet events; the optional Level I context
   handles CAN4VSCP events. Both contexts share the application registers and
   decision matrix.
5. The VSCP core handles register operations, heartbeat and capabilities
   work, the decision matrix, and Blinky behavior.

Ethernet transport events are queued for the Level II context. CAN frames are
polled and processed by the Level I context. Events produced by the node are
sent to each enabled transport.

The MAC address is derived from the MCU unique ID and is locally administered
(`02:xx:xx:xx:xx:xx`). The node GUID is formed from the fixed prefix
`FF:FF:FF:FF:FF:FF:FF:FE`, the six-byte MAC address, and two zero bytes.

Register values are saved in the final 4 KB flash sector. A save is delayed
until one second after the last register change, so a group of writes does not
cause repeated flash erases. The stored data includes a version and checksum;
invalid or absent data is replaced by the defaults.

## Transports

Transports can be enabled independently in
[`main/vscp-projdefs.h`](../main/vscp-projdefs.h). Enabled transports operate
at the same time.

| Transport | Default | Setting |
| --- | --- | --- |
| VSCP link protocol over TCP/IP | Port `9598`, up to 3 clients; user `vscp`, password `secret` | `BLINKY_ENABLE_LINK` |
| VSCP frames over UDP | Port `33333`, broadcast destination `255.255.255.255` | `BLINKY_ENABLE_UDP` |
| VSCP multicast | Group `224.0.23.158`, port `44444` | `BLINKY_ENABLE_MULTICAST` |
| VSCP JSON over MQTT | Disabled; broker `192.168.1.9:1883` when enabled | `BLINKY_ENABLE_MQTT` |
| CAN4VSCP (Level I) | Disabled; CAN0 at `125 kbit/s` when enabled | `BLINKY_ENABLE_CAN` |

The default link-protocol credentials are public project defaults. Set
credentials appropriate to your network before connecting the node to an
untrusted network. UDP and multicast frames are not encrypted.

When MQTT is enabled, events are published on
`vscp/{guid}/{class}/{type}` and received on `vscp/{guid}/in` by default.
MQTT broker, port, credentials, and topics can be changed through the
`BLINKY_MQTT_*` settings.

CAN4VSCP uses extended 29-bit CAN identifiers and carries Level I events
(classes 0-511, up to 8 data bytes). Level II-only events and larger payloads
are not sent on CAN. See [CAN transceiver connection](#can-transceiver-connection)
for wiring. The default nickname is `0x10`; configure a unique nickname for
each node on a shared CAN bus, or set the nickname unassigned to use nickname
discovery.

## Blinky behavior

The red LED can be controlled directly or by the decision matrix. Its default
blink interval is 500 ms. The green LED indicates network address status.

With the default control register (`0xCE`), a debounced button press sends a
`CLASS1.CONTROL` TURN-ON event and a `CLASS1.INFORMATION` START event. Release
sends TURN-OFF and STOP events. Button event data uses register 10 for byte 0
and registers 11-12 for zone and subzone.

The Blinky decision matrix has four Level I rows, eight bytes per row, at
registers `0x60` through `0x7F`. Its actions include setting, turning on/off,
toggling, starting or stopping the LED blink, and clearing the millisecond
counter.

See the [VSCP Blinky documentation](https://github.com/grodansparadis/vscp/wiki/Blinky-Documentation)
and [MDF](https://eurosource.se/blinky0.json) for the Blinky model and
configuration.

## Registers

User registers are on page 0. Registers marked persistent are saved to flash.

| Register | Description | Persistence |
| --- | --- | --- |
| `0` | Zone | Yes |
| `1` | Subzone | Yes |
| `2` | Status: bit 1 is LED on; bit 0 is button pressed | No |
| `3` | Control: LED, button events, and counter enable bits | Yes |
| `4-5` | Blink interval in milliseconds, most-significant byte first | Yes |
| `6-9` | 32-bit millisecond counter, most-significant byte first | No |
| `10` | Byte 0 of button TURN-ON/TURN-OFF event data | Yes |
| `11-12` | Zone and subzone of button event data | Yes |
| `0x60-0x7F` | Four decision-matrix rows of eight bytes each | Yes |

Writing any counter byte clears the counter. The counter runs when enabled by
the control register; its wrap sets alarm bit 7.

## Build and flash

Install CMake and an Arm GNU toolchain (`gcc-arm-none-eabi` and
`libnewlib-arm-none-eabi`). Configure and build from the repository root:

```sh
cmake -B build
cmake --build build --parallel 4
```

The build produces `build/vscp-blinky.elf`, `build/vscp-blinky.bin`, and
`build/vscp-blinky.hex`. Dependencies including lwIP, CMSIS, cJSON, and
vscp-firmware are fetched at configure time. The NXP MCUXpresso SDK files for
MK64F12, including the FlexCAN driver, are vendored under `sdk/`.

The `.bin` can be copied to the FRDM-K64F's OpenSDA mass-storage drive:

```sh
cp build/vscp-blinky.bin /media/$USER/FRDM-K64FD/
```

Alternatively, flash with pyOCD:

```sh
pyocd flash -t k64f build/vscp-blinky.bin
```

## Configuration

Project settings are defined in
[`main/vscp-projdefs.h`](../main/vscp-projdefs.h). To override settings
without editing that file, copy
[`blinky_local.cmake.example`](../blinky_local.cmake.example) to
`blinky_local.cmake`, then edit the `BLINKY_DEFINES` list. For example:

```cmake
set(BLINKY_DEFINES
    "BLINKY_ENABLE_MQTT=1"
    "BLINKY_MQTT_BROKER=\"192.168.1.9\""
    "BLINKY_ENABLE_CAN=1"
    "BLINKY_IP=\"192.168.1.70\""
    "BLINKY_GATEWAY=\"192.168.1.1\""
    CACHE STRING "" FORCE)
```

An empty `BLINKY_IP` selects DHCP. When using a static address, set the
netmask and gateway as needed. After changing settings, reconfigure the build
directory:

```sh
cmake -B build
cmake --build build --parallel 4
```

## Connect to the node

The default VSCP link protocol server listens on port `9598`. Connect with
Netcat using the default credentials:

```text
nc 192.168.1.183 9598
user vscp
pass secret
```

You can also connect with VSCP Works by adding a TCP/IP connection to the
node. Use the link protocol to inspect or change registers, receive events,
and configure the decision matrix. The multicast and UDP transports can
exchange VSCP frames with other nodes or tools on the network.

## References

- [Project README](../README.md)
- [VSCP TCP/IP link protocol](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_tcpiplink)
- [VSCP over UDP](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_udp)
- [VSCP over multicast](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_multicast)
- [VSCP over MQTT](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_mqtt)
