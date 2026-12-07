/*
  vscp-projdefs.h - Project definitions for the NXP FRDM-K64F VSCP Blinky

  The transports and the network settings are selected here. Every BLINKY_*
  setting can also be set from CMake (add_compile_definitions() in
  blinky_local.cmake, or -D on the command line) without editing this file.

  This file is also read by the vscp-firmware code (firmware helper,
  VSCP link protocol and Level II firmware).

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#ifndef _VSCP_PROJDEFS_H_
#define _VSCP_PROJDEFS_H_

// ---------------------------------------------------------------------------
//                          Transports (1 = on, 0 = off)
// ---------------------------------------------------------------------------

// #ifndef lets a build-time definition override each default below.
#ifndef BLINKY_ENABLE_LINK
#define BLINKY_ENABLE_LINK 1 // VSCP link protocol (TCP/IP) server
#endif
#ifndef BLINKY_ENABLE_UDP
#define BLINKY_ENABLE_UDP 1 // VSCP frames over UDP
#endif
#ifndef BLINKY_ENABLE_MULTICAST
#define BLINKY_ENABLE_MULTICAST 1 // VSCP frames on the VSCP multicast group
#endif
#ifndef BLINKY_ENABLE_MQTT
#define BLINKY_ENABLE_MQTT 0 // VSCP JSON events over MQTT (set the broker below)
#endif
#ifndef BLINKY_ENABLE_CAN
#define BLINKY_ENABLE_CAN 0 // CAN4VSCP Level I (requires an external CAN transceiver)
#endif

// ---------------------------------------------------------------------------
//                                 Network
// ---------------------------------------------------------------------------

#ifndef BLINKY_IP
#define BLINKY_IP "" // Static IPv4 address, "" = DHCP
#endif
#ifndef BLINKY_NETMASK
#define BLINKY_NETMASK "255.255.255.0"
#endif
#ifndef BLINKY_GATEWAY
#define BLINKY_GATEWAY ""
#endif
#ifndef BLINKY_SNTP_SERVER
#define BLINKY_SNTP_SERVER "216.239.35.0" // time.google.com, "" = no SNTP
#endif

// VSCP link protocol
#ifndef BLINKY_LINK_PORT
#define BLINKY_LINK_PORT 9598
#endif
#ifndef BLINKY_LINK_MAX_CLIENTS
#define BLINKY_LINK_MAX_CLIENTS 3
#endif
#ifndef BLINKY_LINK_USER
#define BLINKY_LINK_USER "vscp"
#endif
#ifndef BLINKY_LINK_PASSWORD
#define BLINKY_LINK_PASSWORD "secret"
#endif

// UDP
#ifndef BLINKY_UDP_PORT
#define BLINKY_UDP_PORT 33333
#endif
#ifndef BLINKY_UDP_REMOTE_HOST
#define BLINKY_UDP_REMOTE_HOST "255.255.255.255" // Events are sent here
#endif

// Multicast
#ifndef BLINKY_MULTICAST_GROUP
#define BLINKY_MULTICAST_GROUP "224.0.23.158"
#endif
#ifndef BLINKY_MULTICAST_PORT
#define BLINKY_MULTICAST_PORT 44444
#endif
#ifndef BLINKY_MULTICAST_TTL
#define BLINKY_MULTICAST_TTL 1
#endif

// MQTT
#ifndef BLINKY_MQTT_BROKER
#define BLINKY_MQTT_BROKER "192.168.1.9" // IPv4 address
#endif
#ifndef BLINKY_MQTT_PORT
#define BLINKY_MQTT_PORT 1883
#endif
#ifndef BLINKY_MQTT_USER
#define BLINKY_MQTT_USER ""
#endif
#ifndef BLINKY_MQTT_PASSWORD
#define BLINKY_MQTT_PASSWORD ""
#endif
#ifndef BLINKY_MQTT_PUBLISH_TOPIC
#define BLINKY_MQTT_PUBLISH_TOPIC "vscp/{guid}/{class}/{type}"
#endif
#ifndef BLINKY_MQTT_SUBSCRIBE_TOPIC
#define BLINKY_MQTT_SUBSCRIBE_TOPIC "vscp/{guid}/in"
#endif

// ---------------------------------------------------------------------------
//                              vscp-firmware
// ---------------------------------------------------------------------------

#include <stdio.h>

// Log output from the vscp-firmware code (off)
#define LOGSTR(...) // printf(__VA_ARGS__)

#define VSCP_FWHLP_BINARY_FRAME_SUPPORT // UDP/multicast frames
#if BLINKY_ENABLE_MQTT
#define VSCP_FWHLP_JSON_SUPPORT // MQTT (VSCP JSON events, cJSON)
#endif

// Level II firmware
#define THIS_FIRMWARE_DEVICE_NAME     "VSCP FRDM-K64F Ethernet blinky"
#define THIS_FIRMWARE_MAJOR_VERSION   (0u)
#define THIS_FIRMWARE_MINOR_VERSION   (1u)
#define THIS_FIRMWARE_RELEASE_VERSION (0u)
#define THIS_FIRMWARE_BUILD_VERSION   (0u)

#define THIS_FIRMWARE_ENABLE_ERROR_REPORTING

// VSCP link protocol
#define THIS_FIRMWARE_TCPIP_LINK_MAX_BUFFER         2816u // Event text (retr): a full Level II event (512 data bytes)
#define THIS_FIRMWARE_TCPIP_LINK_ENABLE_RCVLOOP_CMD 1

#endif // _VSCP_PROJDEFS_H_
