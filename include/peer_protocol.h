#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "quiet_hours.h"

namespace peer {

constexpr uint32_t STATUS_MAGIC = 0x44594344;
constexpr uint32_t EMOJI_MAGIC = 0x454D4F4A;
constexpr uint32_t TIME_MAGIC = 0x43594454;
constexpr uint32_t MIN_UTC = 1704067200;
constexpr uint32_t MAX_UTC = 4102444800;

enum class Emoji : uint8_t { None = 0, Smiley = 1, Heart = 2 };

struct StatusPacket {
  uint32_t magic;
  uint32_t revision;
  uint8_t busy;
};

struct EmojiPacket {
  uint32_t magic;
  uint32_t messageId;
  uint8_t emoji;
};

struct TimePacket {
  uint32_t magic;
  uint32_t unixSeconds;
  uint16_t quietStartMinute;
  uint16_t quietEndMinute;
  uint16_t wakeSeconds;
  uint16_t reserved;
};

static_assert(sizeof(StatusPacket) == 12, "Status packet wire format changed");
static_assert(sizeof(EmojiPacket) == 12, "Emoji packet wire format changed");
static_assert(sizeof(TimePacket) == 16, "Time packet must fit the default BLE write payload");

inline bool decodeStatus(const uint8_t* data, size_t length, StatusPacket& packet) {
  if (length != sizeof(packet)) {
    return false;
  }
  memcpy(&packet, data, sizeof(packet));
  return packet.magic == STATUS_MAGIC && packet.busy <= 1;
}

inline bool decodeEmoji(const uint8_t* data, size_t length, EmojiPacket& packet) {
  if (length != sizeof(packet)) {
    return false;
  }
  memcpy(&packet, data, sizeof(packet));
  return packet.magic == EMOJI_MAGIC
      && (packet.emoji == static_cast<uint8_t>(Emoji::Smiley)
          || packet.emoji == static_cast<uint8_t>(Emoji::Heart));
}

inline bool decodeTime(const uint8_t* data, size_t length, TimePacket& packet) {
  if (length != sizeof(packet)) {
    return false;
  }
  memcpy(&packet, data, sizeof(packet));
  const quiet_hours::Config config{
      packet.quietStartMinute, packet.quietEndMinute, packet.wakeSeconds};
  return packet.magic == TIME_MAGIC && packet.unixSeconds >= MIN_UTC
      && packet.unixSeconds <= MAX_UTC && packet.reserved == 0
      && quiet_hours::validConfig(config);
}

}  // namespace peer
