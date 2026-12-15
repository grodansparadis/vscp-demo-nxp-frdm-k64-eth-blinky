# vscp-demo-nxp-frdm-k64-eth-blinky

The [VSCP](https://www.vscp.org) Blinky demo node on the
[NXP FRDM-K64F](https://www.nxp.com/design/design-center/development-boards-and-designs/FRDM-K64F)
(MK64FN1M0VLL12 Cortex-M4F with 100 Mbit Ethernet). It has an LED that can be
turned on and off or blink, a button that sends events, a millisecond counter
and a decision matrix, as described in the
[Blinky documentation](https://github.com/grodansparadis/vscp/wiki/Blinky-Documentation)
and the [Blinky MDF](https://eurosource.se/blinky0.json). The registers are
saved in the last 4 KB sector of the program flash.

Read the [Docsify documentation](https://grodansparadis.github.io/vscp-demo-nxp-frdm-k64-eth-blinky/).
To view it locally, run `python3 -m http.server 8000 --directory docs` and
open <http://localhost:8000/>.

The transports are selected in [main/vscp-projdefs.h](main/vscp-projdefs.h) and run at the same time:

| Transport | Setting | Default | VSCP |
| --- | --- | --- | --- |
| VSCP link protocol (TCP/IP) | `BLINKY_ENABLE_LINK` | On. Port 9598, user `vscp`, password `secret`, up to 3 clients | [Text protocol](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_tcpiplink): login, `send`, `retr`, `rcvloop`, filters, ... |
| UDP | `BLINKY_ENABLE_UDP` | On. Port 33333, events sent to 255.255.255.255 (broadcast) | [VSCP frames](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_udp), one per datagram, not encrypted |
| Multicast | `BLINKY_ENABLE_MULTICAST` | On. Group 224.0.23.158, port 44444 | [VSCP frames](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_multicast) on the VSCP multicast group |
| MQTT | `BLINKY_ENABLE_MQTT` | Off; set the broker | [VSCP JSON events](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_over_mqtt), published on `vscp/{guid}/{class}/{type}`, received on `vscp/{guid}/in` |
| CAN4VSCP | `BLINKY_ENABLE_CAN` | Off; external CAN transceiver required | VSCP Level I events over extended CAN frames at 125 kbit/s |

Events received over any of them are handled by the node (register read/write
and the other protocol events) and run through the decision matrix. Events
from the node are sent over all of them.

## Hardware

| | | |
| --- | --- | --- |
| MCU | MK64FN1M0VLL12 | 120 MHz from the 50 MHz Ethernet clock (MCG PEE), 1 MB flash, 256 KB RAM |
| Ethernet | KSZ8081RNB PHY, RMII | The 50 MHz reference clock comes from the PHY on EXTAL0 |
| LED | Red (RGB LED), PTB22 | The Blinky LED |
| LED | Green (RGB LED), PTE26 | Network: blinks without an IP address, on with one |
| Button | SW2, PTC6 and SW3, PTA4 | The Blinky button (pressed = low). PTA4 is the NMI pin out of reset; it is remuxed to GPIO at start |
| CAN | CAN0, PTB18 TX and PTB19 RX | ALT2; connect through an external CAN transceiver |
| Registers | Program flash | Saved in the last 4 KB sector (0x000FF000) |
| Log | OpenSDA serial port (UART0, PTB16/PTB17) | 115200 8N1 |
| Debug | OpenSDA (DAPLink): mass storage, CMSIS-DAP and serial over one USB cable | |

The node also works without an Ethernet link (LED, button, counter, saved
registers). The Ethernet MAC is set up at start without waiting for a link;
when the link comes up, auto-negotiation is done and the network is started.
CAN4VSCP is independent of Ethernet and can be enabled when an external
transceiver is connected. The FRDM-K64F does not include a CAN transceiver;
do not connect the MCU pins directly to CANH/CANL.

The MAC address is made from the unique id of the chip (a locally
administered address, 02:xx:xx:xx:xx:xx) and the GUID of the node from the
MAC: `FF:FF:FF:FF:FF:FF:FF:FE:<MAC>:00:00`.

## Build and flash

Install an ARM GCC toolchain (`gcc-arm-none-eabi`, `libnewlib-arm-none-eabi`)
and CMake. lwIP 2.1.3, vscp-firmware, the CMSIS headers and cJSON are fetched
when the project is configured; the NXP MCUXpresso SDK files for the MK64F12
(BSD-3-Clause) are vendored in [sdk/](sdk/).

```bash
git clone https://github.com/grodansparadis/vscp-demo-nxp-frdm-k64-eth-blinky.git
cd vscp-demo-nxp-frdm-k64-eth-blinky
cmake -B build
cmake --build build -j4
```

This gives `build/vscp-blinky.elf`, `.bin` and `.hex`. The easiest way to
flash is the OpenSDA (DAPLink) mass storage device: copy the `.bin` onto the
`FRDM-K64FD` drive that appears when the board is connected over USB:

```bash
cp build/vscp-blinky.bin /media/$USER/FRDM-K64FD/
```

Or with [pyocd](https://pyocd.io/) (`pip install pyocd`):

```bash
pyocd flash -t k64f build/vscp-blinky.bin
```

Or with OpenOCD (needs the CMSIS-DAP HID backend):

```bash
openocd -f interface/cmsis-dap.cfg -c "cmsis_dap_backend hid" -f target/kx.cfg \
  -c "program build/vscp-blinky.elf verify reset exit"
```

The log is on the OpenSDA serial port (115200 8N1):

```text
VSCP Blinky demo for the NXP FRDM-K64F 0.1.0
Transports: link udp multicast
MAC 02:30:25:9F:EB:03
Ethernet: KSZ8081 PHY at address 0
No saved registers, using the defaults
Ethernet link up, 100 Mbit/s full duplex
DHCP: asking for an address
IP address 192.168.1.183
VSCP link protocol server on port 9598 (3 clients)
UDP: port 33333, events to 255.255.255.255
Multicast: group 224.0.23.158 port 44444
```

### Settings

All settings are in [main/vscp-projdefs.h](main/vscp-projdefs.h). Each can
also be set without editing the file, with `-DBLINKY_DEFINES="..."` or in
`blinky_local.cmake` (not committed, see
[blinky_local.cmake.example](blinky_local.cmake.example)):

```bash
cmake -B build "-DBLINKY_DEFINES=BLINKY_ENABLE_MQTT=1;BLINKY_MQTT_BROKER=\"192.168.1.9\";BLINKY_ENABLE_CAN=1"
```

CAN4VSCP uses CAN0 at 125 kbit/s on PTB18/PTB19. Use a CAN transceiver and
terminate the bus with 120 ohms at each end. CAN4VSCP carries Level I events
only (classes 0-511, up to 8 data bytes); Level II-only events are not sent on
CAN.

A static address instead of DHCP:

```bash
cmake -B build "-DBLINKY_DEFINES=BLINKY_IP=\"192.168.1.200\";BLINKY_GATEWAY=\"192.168.1.1\""
```

## Try it

Talk to the node with the VSCP link protocol (user `vscp`, password
`secret`):

```text
$ nc 192.168.1.183 9598
Welcome to the VSCP FRDM-K64F Blinky demo node
+OK
user vscp
+OK - User name accepted, password please
pass secret
+OK - Ready to work.
rcvloop
...
```

Or with [VSCP Works](https://github.com/grodansparadis/vscp-works-qt), add a
*tcp/ip connection* to port 9598. The node answers scans, its registers can
be read and written, and the decision matrix can be set up to let the LED
follow TURN-ON/TURN-OFF events, for example from the button of another
Blinky node.

- Press SW2 or SW3: the node sends a TURN-ON event (CLASS1.CONTROL) when
  pressed and a TURN-OFF when released.
- Registers 0-12 are the Blinky registers (zone, subzone, status, control,
  blink interval, the millisecond counter and the button event settings);
  0x60-0x7F is the decision matrix (4 rows of 8 bytes), as in the
  [MDF](https://eurosource.se/blinky0.json).

## Repository

| Folder | Content |
| ------ | ------- |
| `main` | The firmware: the node (blinky.c), the transports, the board and the lwIP driver |
| `sdk` | NXP MCUXpresso SDK files for the MK64F12 ([mcux-sdk](https://github.com/nxp-mcuxpresso/mcux-sdk) MCUX_2.16.000, BSD-3-Clause) |
| `cmake` | The ARM GCC toolchain file |

Other Blinky implementations are listed on the
[Blinky wiki page](https://github.com/grodansparadis/vscp/wiki/Blinky).

---
The VSCP Project ([https://www.vscp.org](https://www.vscp.org)) - Copyright © 2000-2026 Åke Hedman and contributors, [the VSCP Project](https://www.vscp.org)

## Manual as PDF

The whole manual is available as a PDF:
[vscp-demo-nxp-frdm-k64-eth-blinky.pdf](https://github.com/grodansparadis/vscp-demo-nxp-frdm-k64-eth-blinky/releases/download/docs-latest/vscp-demo-nxp-frdm-k64-eth-blinky.pdf) (latest, made from the docs on master).
Every release includes the PDF manual of its own version, made by the
**PDF manual** workflow; see [docs/tools/README.md](docs/tools/README.md).
