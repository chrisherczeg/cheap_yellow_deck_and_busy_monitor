#pragma once

#include <stdint.h>

#if __has_include("config.local.h")
#include "config.local.h"
#endif

#ifndef CYD_PEER_MAC
#define CYD_PEER_MAC 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
#endif

#ifndef CYD_DEVICE_NAME
#ifdef CYD_STATUS_ONLY
#define CYD_DEVICE_NAME "Status CYD"
#else
#define CYD_DEVICE_NAME "Desk CYD"
#endif
#endif
#ifndef CYD_ACTION1_LABEL
#define CYD_ACTION1_LABEL "App 1"
#endif
#ifndef CYD_ACTION1_SECOND_LINE
#define CYD_ACTION1_SECOND_LINE nullptr
#endif
#ifndef CYD_ACTION2_LABEL
#define CYD_ACTION2_LABEL "App 2"
#endif
#ifndef CYD_ACTION2_SECOND_LINE
#define CYD_ACTION2_SECOND_LINE nullptr
#endif
#ifndef CYD_ACTION1_COLOR
#define CYD_ACTION1_COLOR 0x03E0
#endif
#ifndef CYD_ACTION2_COLOR
#define CYD_ACTION2_COLOR 0xFDA0
#endif
static constexpr char DEVICE_NAME[] = CYD_DEVICE_NAME;
static constexpr uint8_t PEER_MAC[6] = {CYD_PEER_MAC};
static constexpr uint8_t ESPNOW_CHANNEL = 1;
