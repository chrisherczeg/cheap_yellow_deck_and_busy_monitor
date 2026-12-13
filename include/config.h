#pragma once

#include <stdint.h>

// Replace this placeholder with the MAC address of the paired CYD.
// This lets the project compile; ESP-NOW stays disabled until PEER_MAC is set.
static constexpr char DEVICE_NAME[] = "Desk CYD";
static constexpr uint8_t PEER_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
static constexpr uint8_t ESPNOW_CHANNEL = 1;
