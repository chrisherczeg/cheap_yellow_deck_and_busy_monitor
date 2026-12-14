#pragma once

#if defined(CYD_DEVICE_PROFILE_DESK)
// Replace zeros with the status board's Wi-Fi MAC, not its Bluetooth MAC.
#define CYD_PEER_MAC 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
#define CYD_ACTION1_LABEL "Editor"
#define CYD_ACTION1_SECOND_LINE nullptr
#define CYD_ACTION2_LABEL "Calculator"
#define CYD_ACTION2_SECOND_LINE nullptr
#define CYD_ACTION1_COLOR 0x03E0
#define CYD_ACTION2_COLOR 0xFDA0
#elif defined(CYD_STATUS_ONLY)
// Replace zeros with the app-deck board's Wi-Fi MAC.
#define CYD_PEER_MAC 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
#endif

#define CYD_QUIET_START_MINUTE (22 * 60)
#define CYD_QUIET_END_MINUTE (7 * 60)
#define CYD_TIMEZONE "UTC0"
