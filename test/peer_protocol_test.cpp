#include <assert.h>

#include "peer_protocol.h"

int main() {
  peer::StatusPacket status{peer::STATUS_MAGIC, 7, 1};
  peer::StatusPacket decodedStatus{};
  peer::EmojiPacket decodedEmoji{};
  const auto* statusBytes = reinterpret_cast<const uint8_t*>(&status);
  assert(peer::decodeStatus(statusBytes, sizeof(status), decodedStatus));
  assert(decodedStatus.revision == 7 && decodedStatus.busy == 1);
  assert(!peer::decodeEmoji(statusBytes, sizeof(status), decodedEmoji));
  assert(!peer::decodeStatus(statusBytes, sizeof(status) - 1, decodedStatus));
  status.busy = 2;
  assert(!peer::decodeStatus(statusBytes, sizeof(status), decodedStatus));

  peer::EmojiPacket emoji{peer::EMOJI_MAGIC, 42, static_cast<uint8_t>(peer::Emoji::Smiley)};
  const auto* emojiBytes = reinterpret_cast<const uint8_t*>(&emoji);
  assert(peer::decodeEmoji(emojiBytes, sizeof(emoji), decodedEmoji));
  assert(decodedEmoji.messageId == 42);
  assert(decodedEmoji.emoji == static_cast<uint8_t>(peer::Emoji::Smiley));
  assert(!peer::decodeStatus(emojiBytes, sizeof(emoji), decodedStatus));
  assert(!peer::decodeEmoji(emojiBytes, sizeof(emoji) - 1, decodedEmoji));
  emoji.emoji = static_cast<uint8_t>(peer::Emoji::Heart);
  assert(peer::decodeEmoji(emojiBytes, sizeof(emoji), decodedEmoji));
  emoji.emoji = 3;
  assert(!peer::decodeEmoji(emojiBytes, sizeof(emoji), decodedEmoji));
  emoji.emoji = static_cast<uint8_t>(peer::Emoji::None);
  assert(!peer::decodeEmoji(emojiBytes, sizeof(emoji), decodedEmoji));
  emoji.magic = 0;
  assert(!peer::decodeEmoji(emojiBytes, sizeof(emoji), decodedEmoji));

  peer::TimePacket time{peer::TIME_MAGIC, 1797274800, 22 * 60, 7 * 60, 120, 0};
  peer::TimePacket decodedTime{};
  const auto* timeBytes = reinterpret_cast<const uint8_t*>(&time);
  assert(peer::decodeTime(timeBytes, sizeof(time), decodedTime));
  assert(decodedTime.unixSeconds == time.unixSeconds && decodedTime.wakeSeconds == 120);
  assert(!peer::decodeTime(timeBytes, sizeof(time) - 1, decodedTime));
  assert(!peer::decodeEmoji(timeBytes, sizeof(time), decodedEmoji));
  time.quietStartMinute = 1440;
  assert(!peer::decodeTime(timeBytes, sizeof(time), decodedTime));
  time.quietStartMinute = 1320;
  time.wakeSeconds = 0;
  assert(!peer::decodeTime(timeBytes, sizeof(time), decodedTime));
  time.wakeSeconds = 120;
  time.unixSeconds = 0;
  assert(!peer::decodeTime(timeBytes, sizeof(time), decodedTime));
  time.unixSeconds = peer::MIN_UTC;
  time.reserved = 1;
  assert(!peer::decodeTime(timeBytes, sizeof(time), decodedTime));
}
