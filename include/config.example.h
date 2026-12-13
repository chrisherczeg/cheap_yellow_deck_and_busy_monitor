#pragma once

// Copy this file to config.h and replace these values before flashing.
static constexpr char DEVICE_NAME[] = "Desk CYD";

// Run WiFi.macAddress() while paired with the serial monitor to find the
// address. Use the other board's address here, not this board's address.
static constexpr uint8_t PEER_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// Both boards must use the same channel and should be in range of one another.
static constexpr uint8_t ESPNOW_CHANNEL = 1;
