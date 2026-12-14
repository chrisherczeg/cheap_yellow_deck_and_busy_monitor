#include <Arduino.h>
#include <math.h>
#include <sys/time.h>
#ifdef CYD_EMULATOR
#include <TFT_eSPI.h>
#else
#include <LovyanGFX.hpp>
#endif
#include <Preferences.h>
#ifndef CYD_EMULATOR
#ifndef CYD_STATUS_ONLY
#include <NimBLEDevice.h>
#endif
#include <WiFi.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_wifi.h>
#endif

#include "config.h"
#include "peer_protocol.h"
#include "quiet_hours.h"

namespace {

constexpr uint16_t SCREEN_WIDTH = 320;
constexpr uint16_t SCREEN_HEIGHT = 240;
constexpr uint16_t DECK_WIDTH = 160;
using peer::Emoji;
using peer::EmojiPacket;
using peer::StatusPacket;
using peer::TimePacket;
constexpr uint16_t TOUCH_RELEASE_MS = 60;
constexpr uint16_t ACTION_ANIMATION_MS = 280;
constexpr int16_t ACTION_MARGIN = 8;
constexpr int16_t ACTION_GAP = 6;
constexpr int16_t ACTION_WIDTH = (DECK_WIDTH - ACTION_MARGIN * 2 - ACTION_GAP) / 2;
constexpr int16_t ACTION_HEIGHT = 103;
constexpr uint32_t STATUS_HEARTBEAT_MS = 2000;
constexpr uint32_t PEER_TIMEOUT_MS = 7000;
constexpr uint32_t EMOJI_DISPLAY_MS = 5000;
constexpr uint32_t TIME_RELAY_MS = 10000;
#ifdef CYD_STATUS_ONLY
constexpr int16_t STATUS_LEFT = 8;
constexpr int16_t STATUS_WIDTH = 304;
constexpr uint8_t STATUS_FONT = 3;
constexpr int16_t PARTNER_HEIGHT = 74;
constexpr int16_t PARTNER_VALUE_Y = 56;
constexpr int16_t MY_TOP = 90;
constexpr int16_t MY_HEIGHT = 74;
constexpr int16_t MY_LABEL_Y = 106;
constexpr int16_t MY_VALUE_Y = 136;
constexpr int16_t MY_HINT_Y = 156;
#else
constexpr int16_t STATUS_LEFT = 171;
constexpr int16_t STATUS_WIDTH = 137;
constexpr uint8_t STATUS_FONT = 3;
constexpr int16_t PARTNER_HEIGHT = 94;
constexpr int16_t PARTNER_VALUE_Y = 61;
constexpr int16_t MY_TOP = 110;
constexpr int16_t MY_HEIGHT = 102;
constexpr int16_t MY_LABEL_Y = 130;
constexpr int16_t MY_VALUE_Y = 164;
constexpr int16_t MY_HINT_Y = 198;
#endif
constexpr char BLE_SERVICE_UUID[] = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1000";
constexpr char BLE_BUTTON_UUID[] = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1001";
constexpr char BLE_TIME_UUID[] = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1002";

#ifdef CYD_EMULATOR
class CydDisplay : public TFT_eSPI {
public:
  void setBrightness(uint8_t) {}

  bool getTouch(int32_t* x, int32_t* y) {
    if (digitalRead(36) == HIGH) {
      return false;
    }

    digitalWrite(33, LOW);
    delayMicroseconds(2);
    const uint16_t z1 = readChannel(0xB1);
    const uint16_t z2 = readChannel(0xC1);
    if (static_cast<int32_t>(z1) + 4095 - static_cast<int32_t>(z2) < 350) {
      readChannel(0x90);
      digitalWrite(33, HIGH);
      return false;
    }

    const uint16_t rawShort = readChannel(0xD1);
    const uint16_t rawLong = readChannel(0x91);
    readChannel(0x90);
    digitalWrite(33, HIGH);

    *x = constrain(
        map(static_cast<long>(rawLong), 200, 3700, 0, SCREEN_WIDTH - 1), 0, SCREEN_WIDTH - 1);
    *y = constrain(
        map(static_cast<long>(rawShort), 240, 3800, 0, SCREEN_HEIGHT - 1),
        0,
        SCREEN_HEIGHT - 1);
    return true;
  }

  void beginTouch() {
    pinMode(25, OUTPUT);
    pinMode(32, OUTPUT);
    pinMode(39, INPUT);
    pinMode(33, OUTPUT);
    pinMode(36, INPUT);
    digitalWrite(25, LOW);
    digitalWrite(32, LOW);
    digitalWrite(33, HIGH);
  }

private:
  static uint16_t readChannel(uint8_t command) {
    uint16_t result = 0;
    digitalWrite(25, LOW);
    for (int8_t bit = 7; bit >= 0; --bit) {
      digitalWrite(32, (command >> bit) & 1);
      delayMicroseconds(1);
      digitalWrite(25, HIGH);
      delayMicroseconds(1);
      digitalWrite(25, LOW);
    }

    digitalWrite(32, LOW);
    delayMicroseconds(2);
    digitalWrite(25, HIGH);
    delayMicroseconds(1);
    digitalWrite(25, LOW);
    delayMicroseconds(1);

    for (int8_t bit = 11; bit >= 0; --bit) {
      digitalWrite(25, HIGH);
      delayMicroseconds(1);
      if (digitalRead(39) == HIGH) {
        result |= 1U << bit;
      }
      digitalWrite(25, LOW);
      delayMicroseconds(1);
    }

    for (uint8_t bit = 0; bit < 3; ++bit) {
      digitalWrite(25, HIGH);
      delayMicroseconds(1);
      digitalWrite(25, LOW);
      delayMicroseconds(1);
    }
    return result;
  }
};
#else
class CydDisplay : public lgfx::LGFX_Device {
public:
  CydDisplay() {
    auto busConfig = bus_.config();
    busConfig.spi_host = SPI3_HOST;
    busConfig.spi_mode = 0;
    busConfig.freq_write = 55000000;
    busConfig.freq_read = 16000000;
    busConfig.pin_sclk = 14;
    busConfig.pin_mosi = 13;
    busConfig.pin_miso = 12;
    busConfig.pin_dc = 2;
    busConfig.spi_3wire = false;
    bus_.config(busConfig);
    panel_.setBus(&bus_);

    auto panelConfig = panel_.config();
    panelConfig.pin_cs = 15;
    panelConfig.pin_rst = -1;
    panelConfig.panel_width = 240;
    panelConfig.panel_height = 320;
    panelConfig.memory_width = 240;
    panelConfig.memory_height = 320;
    panelConfig.offset_rotation = 0;
    panelConfig.readable = true;
#ifdef CYD_ST7789
    panelConfig.rgb_order = false;
#else
    panelConfig.rgb_order = true;
#endif
    panel_.config(panelConfig);

    auto touchConfig = touch_.config();
    touchConfig.spi_host = SPI2_HOST;
    touchConfig.freq = 2500000;
    touchConfig.pin_sclk = 25;
    touchConfig.pin_mosi = 32;
    touchConfig.pin_miso = 39;
    touchConfig.pin_cs = 33;
    touchConfig.pin_int = 36;
#ifdef CYD_ST7789
    touchConfig.x_min = 300;
    touchConfig.x_max = 3900;
    touchConfig.y_min = 3700;
    touchConfig.y_max = 200;
    touchConfig.offset_rotation = 2;
#endif
    touch_.config(touchConfig);
    panel_.setTouch(&touch_);

    setPanel(&panel_);
  }

private:
  lgfx::Bus_SPI bus_;
#ifdef CYD_ST7789
  lgfx::Panel_ST7789 panel_;
#else
  lgfx::Panel_ILI9341 panel_;
#endif
  lgfx::Touch_XPT2046 touch_;
};
#endif

#if defined(CYD_CUSTOM_ACTIONS) || defined(CYD_STATUS_ONLY)
const char* const ACTION_LABELS[4][2] = {
    {CYD_ACTION1_LABEL, CYD_ACTION1_SECOND_LINE},
    {CYD_ACTION2_LABEL, CYD_ACTION2_SECOND_LINE}, {"", nullptr}, {"", nullptr}};
const uint16_t ACTION_COLORS[4] = {
    CYD_ACTION1_COLOR, CYD_ACTION2_COLOR, TFT_DARKGREY, TFT_DARKGREY};
#else
const char* const ACTION_LABELS[4][2] = {
    {"ChatGPT", nullptr}, {"Claude", nullptr}, {"WRITING", "DESK"}, {"Screenshot", nullptr}};
const uint16_t ACTION_COLORS[4] = {TFT_DARKGREEN, TFT_ORANGE, TFT_PURPLE, TFT_BLUE};
#endif

CydDisplay display;
Preferences preferences;
quiet_hours::Controller quietHours;
bool backlightLit = false;
#if !defined(CYD_EMULATOR) && !defined(CYD_STATUS_ONLY)
NimBLECharacteristic* buttonCharacteristic = nullptr;
#endif
bool myBusy = false;
bool partnerBusy = false;
bool peerConfigured = false;
bool peerOnline = false;
#ifndef CYD_EMULATOR
uint32_t lastStatusSentAt = 0;
uint32_t lastPeerSeenAt = 0;
bool peerStatusReceived = false;
StatusPacket pendingPacket{};
volatile bool packetPending = false;
EmojiPacket pendingEmojiPacket{};
volatile bool emojiPacketPending = false;
bool emojiReceived = false;
uint32_t lastEmojiId = 0;
TimePacket pendingTimePacket{};
volatile bool timePacketPending = false;
bool pendingTimeFromPc = false;
bool timeFromPc = false;
uint32_t lastTimeRelayAt = 0;
portMUX_TYPE packetMux = portMUX_INITIALIZER_UNLOCKED;
#ifndef CYD_STATUS_ONLY
bool bleConnected = false;
#endif
#endif
uint32_t myRevision = 0;
uint32_t partnerRevision = 0;
uint32_t lastTouchSeenAt = 0;
bool touchHeld = false;
int8_t animatedButton = -1;
uint32_t animationStartedAt = 0;
uint32_t animationFrameAt = 0;
Emoji displayedEmoji = Emoji::None;
uint32_t emojiStartedAt = 0;
volatile bool statusChanged = false;

#ifndef CYD_EMULATOR
bool macIsUnconfigured(const uint8_t mac[6]) {
  for (size_t index = 0; index < 6; ++index) {
    if (mac[index] != 0) {
      return false;
    }
  }
  return true;
}
#endif

uint16_t blendColor(uint16_t base, uint8_t amount) {
  const uint16_t red = (base >> 11) & 31;
  const uint16_t green = (base >> 5) & 63;
  const uint16_t blue = base & 31;
  return ((red + (31 - red) * amount / 255) << 11)
      | ((green + (63 - green) * amount / 255) << 5)
      | (blue + (31 - blue) * amount / 255);
}

void drawCenteredText(const String& text, int16_t x, int16_t y, int16_t width, uint8_t textSize) {
  display.setTextDatum(MC_DATUM);
  display.setTextSize(textSize);
  display.drawString(text, x + width / 2, y);
  display.setTextDatum(TL_DATUM);
}

void drawEmoji(Emoji emoji, int16_t x, int16_t y, int16_t radius) {
  if (emoji == Emoji::Heart) {
    constexpr float radiansPerDegree = 0.01745329252f;
    int16_t previousX = x;
    int16_t previousY = y - static_cast<int16_t>(lroundf(7.5f * radius / 14.5f));
    for (uint16_t angle = 3; angle <= 360; angle += 3) {
      const float radians = angle * radiansPerDegree;
      const float sine = sinf(radians);
      const int16_t nextX = x + static_cast<int16_t>(lroundf(radius * sine * sine * sine));
      const float curve = 13 * cosf(radians) - 5 * cosf(2 * radians)
          - 2 * cosf(3 * radians) - cosf(4 * radians);
      const int16_t nextY =
          y - static_cast<int16_t>(lroundf((curve + 2.5f) * radius / 14.5f));
      display.fillTriangle(x, y, previousX, previousY, nextX, nextY, TFT_RED);
      previousX = nextX;
      previousY = nextY;
    }
    return;
  }
  display.fillCircle(x, y, radius, TFT_YELLOW);
  const int16_t eyeRadius = radius >= 9 ? radius / 9 : 1;
  display.fillCircle(x - radius / 3, y - radius / 4, eyeRadius, TFT_BLACK);
  display.fillCircle(x + radius / 3, y - radius / 4, eyeRadius, TFT_BLACK);
  constexpr float radiansPerDegree = 0.01745329252f;
  const float mouthRadius = radius * 0.65f;
  const int16_t strokeRadius = radius / 24;
  for (uint16_t angle = 25; angle <= 155; angle += 2) {
    const float radians = angle * radiansPerDegree;
    display.fillCircle(
        x + static_cast<int16_t>(lroundf(cosf(radians) * mouthRadius)),
        y - radius / 20 + static_cast<int16_t>(lroundf(sinf(radians) * mouthRadius)),
        strokeRadius, TFT_BLACK);
  }
}

struct ButtonRect {
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
};

ButtonRect actionRect(uint8_t index) {
#ifdef CYD_STATUS_ONLY
  return {static_cast<int16_t>(8 + (index - 2) * 156), 172, 148, 42};
#else
  return {
      static_cast<int16_t>(ACTION_MARGIN + (index % 2) * (ACTION_WIDTH + ACTION_GAP)),
      static_cast<int16_t>(ACTION_MARGIN + (index / 2) * (ACTION_HEIGHT + ACTION_GAP)),
      ACTION_WIDTH, ACTION_HEIGHT};
#endif
}

#ifndef CYD_STATUS_ONLY
void drawCenteredLines(
    const char* first,
    const char* second,
    int16_t x,
    int16_t y,
    int16_t width,
    uint8_t textSize) {
  drawCenteredText(first, x, y - 6, width, textSize);
  if (second) {
    drawCenteredText(second, x, y + 6, width, textSize);
  }
}
#endif

uint8_t actionHighlight(uint8_t index) {
  const uint32_t elapsed = millis() - animationStartedAt;
  if (animatedButton != index || elapsed >= ACTION_ANIMATION_MS) {
    return 0;
  }
  return 180 * (ACTION_ANIMATION_MS - elapsed) / ACTION_ANIMATION_MS;
}

void drawActionButton(uint8_t index, uint8_t highlight = 0) {
  const ButtonRect rect = actionRect(index);
  const int16_t x = rect.x;
  const int16_t y = rect.y;
  const uint16_t color = blendColor(ACTION_COLORS[index], highlight);
  display.startWrite();
  display.fillRoundRect(x, y, rect.width, rect.height, 8, color);
  if (highlight) {
    display.drawRoundRect(x + 1, y + 1, rect.width - 2, rect.height - 2, 7,
                          blendColor(color, highlight));
  }
#if defined(CYD_CUSTOM_ACTIONS) || defined(CYD_STATUS_ONLY)
  if (index >= 2) {
    drawEmoji(index == 2 ? Emoji::Smiley : Emoji::Heart,
              x + rect.width / 2, y + rect.height / 2,
              (rect.width < rect.height ? rect.width : rect.height) / 2 - 7);
    display.endWrite();
    return;
  }
#endif
#ifndef CYD_STATUS_ONLY
  display.setTextColor(TFT_WHITE, color);
  drawCenteredText(String(index + 1), x, y + 34, ACTION_WIDTH, 3);
  if (ACTION_LABELS[index][1]) {
    drawCenteredLines(ACTION_LABELS[index][0], ACTION_LABELS[index][1],
                      x, y + 73, ACTION_WIDTH, 1);
  } else {
    drawCenteredText(ACTION_LABELS[index][0], x, y + 73, ACTION_WIDTH, 1);
  }
#endif
  display.endWrite();
}

void animateAction(uint8_t index) {
  if (animatedButton >= 0 && animatedButton != index) {
    drawActionButton(animatedButton);
  }
  animatedButton = index;
  animationStartedAt = millis();
  animationFrameAt = animationStartedAt;
  drawActionButton(index, 180);
}

void updateActionAnimation() {
  if (!backlightLit || animatedButton < 0 || millis() - animationFrameAt < 25) {
    return;
  }
  animationFrameAt = millis();
  const uint8_t index = animatedButton;
  const uint8_t highlight = actionHighlight(index);
  drawActionButton(index, highlight);
  if (!highlight) {
    animatedButton = -1;
  }
}

void drawScreen() {
  display.fillScreen(TFT_BLACK);
  display.setTextColor(TFT_WHITE, TFT_BLACK);
  if (displayedEmoji != Emoji::None) {
    drawCenteredText("FROM YOUR PARTNER", 0, 19, SCREEN_WIDTH, 2);
    drawEmoji(displayedEmoji, SCREEN_WIDTH / 2, 124, 78);
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    drawCenteredText("tap to dismiss", 0, 224, SCREEN_WIDTH, 1);
    return;
  }
#ifndef CYD_STATUS_ONLY
  for (uint8_t index = 0; index < 4; ++index) {
    drawActionButton(index, actionHighlight(index));
  }

  display.drawFastVLine(DECK_WIDTH, 0, SCREEN_HEIGHT, TFT_DARKGREY);
#else
  drawActionButton(2, actionHighlight(2));
  drawActionButton(3, actionHighlight(3));
#endif
  const uint16_t partnerColor = partnerBusy ? TFT_RED : TFT_DARKGREEN;
  display.fillRoundRect(STATUS_LEFT, 8, STATUS_WIDTH, PARTNER_HEIGHT, 12, partnerColor);
  display.setTextColor(TFT_WHITE);
#ifdef CYD_STATUS_ONLY
  drawCenteredText("PARTNER STATUS", STATUS_LEFT, 24, STATUS_WIDTH, 2);
#else
  drawCenteredLines("PARTNER", "STATUS", 171, 25, 137, 1);
#endif
  drawCenteredText(partnerBusy ? "BUSY" : "FREE", STATUS_LEFT, PARTNER_VALUE_Y,
                    STATUS_WIDTH, STATUS_FONT);

  const uint16_t myColor = myBusy ? TFT_RED : TFT_DARKGREEN;
  display.fillRoundRect(STATUS_LEFT, MY_TOP, STATUS_WIDTH, MY_HEIGHT, 12, myColor);
  display.setTextColor(TFT_WHITE);
#ifdef CYD_STATUS_ONLY
  drawCenteredText("MY STATUS", STATUS_LEFT, MY_LABEL_Y, STATUS_WIDTH, 2);
#else
  drawCenteredLines("MY", "STATUS", 171, 130, 137, 1);
#endif
  drawCenteredText(myBusy ? "BUSY" : "FREE", STATUS_LEFT, MY_VALUE_Y, STATUS_WIDTH, STATUS_FONT);
  drawCenteredText("tap to change", STATUS_LEFT, MY_HINT_Y, STATUS_WIDTH, 1);

  display.fillRect(0, 221, SCREEN_WIDTH, 19, TFT_BLACK);
  display.setTextSize(1);
  display.setTextColor(peerOnline ? TFT_GREEN : TFT_YELLOW);
#ifdef CYD_EMULATOR
  display.drawString("RADIO OFF (EMU)", 8, 226);
#else
  display.drawString(peerConfigured ? (peerOnline ? "PEER ONLINE" : "PEER OFFLINE") : "SET PEER MAC",
                     8, 226);
#endif
#if !defined(CYD_EMULATOR) && !defined(CYD_STATUS_ONLY)
  display.setTextColor(bleConnected ? TFT_CYAN : TFT_DARKGREY);
  display.drawRightString(bleConnected ? "BLE CONNECTED" : "BLE READY", 312, 226);
#elif defined(CYD_EMULATOR)
  display.setTextColor(TFT_DARKGREY);
  display.setTextDatum(MR_DATUM);
  display.drawString("TOUCH + DISPLAY", 312, 226);
  display.setTextDatum(TL_DATUM);
#else
  display.setTextColor(TFT_DARKGREY);
  display.drawRightString("ESP-NOW", 312, 226);
#endif
  display.setTextColor(TFT_WHITE);
}

bool clockIsKnown(time_t epoch) {
  return epoch >= peer::MIN_UTC && epoch <= peer::MAX_UTC;
}

void applyBacklight() {
  const bool wanted = quietHours.isOn();
  if (wanted == backlightLit) {
    return;
  }
  displayedEmoji = Emoji::None;
  animatedButton = -1;
  if (wanted) {
    drawScreen();
    digitalWrite(21, HIGH);
  } else {
    digitalWrite(21, LOW);
  }
  backlightLit = wanted;
  Serial.printf("BACKLIGHT %s\n", wanted ? "ON" : "OFF");
}

void updateBacklight() {
#ifdef CYD_EMULATOR
  quietHours.update(true, 12 * 60, millis());
#else
  const time_t epoch = time(nullptr);
  tm local{};
  const bool known = clockIsKnown(epoch) && quiet_hours::localTime(epoch, local);
  quietHours.update(known, local.tm_hour * 60 + local.tm_min, millis());
#endif
  applyBacklight();
}

void saveStatus() {
  preferences.putBool("myBusy", myBusy);
  preferences.putUInt("myRevision", myRevision);
  preferences.putBool("partnerBusy", partnerBusy);
  preferences.putUInt("partnerRevision", partnerRevision);
}

void sendStatus() {
#ifdef CYD_EMULATOR
  Serial.printf("EMU status: %s\n", myBusy ? "BUSY" : "FREE");
  return;
#else
  if (!peerConfigured) {
    return;
  }
  lastStatusSentAt = millis();

  const StatusPacket packet = {
      peer::STATUS_MAGIC, myRevision, static_cast<uint8_t>(myBusy ? 1 : 0)};
  const esp_err_t result = esp_now_send(PEER_MAC, reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
  if (result != ESP_OK) {
    Serial.printf("ESP-NOW send failed: %s\n", esp_err_to_name(result));
  }
#endif
}

void sendEmoji(Emoji emoji) {
#ifdef CYD_EMULATOR
  Serial.printf("EMU emoji: %u\n", static_cast<unsigned>(emoji));
#else
  if (!peerConfigured) {
    Serial.println("Cannot send emoji: peer MAC is not configured");
    return;
  }
  const EmojiPacket packet{peer::EMOJI_MAGIC, esp_random(), static_cast<uint8_t>(emoji)};
  const esp_err_t result = esp_now_send(
      PEER_MAC, reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
  if (result == ESP_OK) {
    Serial.printf("EMOJI queued: %s\n", emoji == Emoji::Smiley ? "SMILEY" : "HEART");
  } else {
    Serial.printf("Emoji send failed: %s\n", esp_err_to_name(result));
  }
#endif
}

void setMyBusy(bool nextBusy) {
  if (nextBusy == myBusy) {
    return;
  }

  myBusy = nextBusy;
  ++myRevision;
  Serial.printf("MY status: %s (revision %lu)\n", myBusy ? "BUSY" : "FREE",
                static_cast<unsigned long>(myRevision));
  saveStatus();
  drawScreen();
  sendStatus();
}

#ifndef CYD_EMULATOR
void onReceive(const esp_now_recv_info_t* info, const uint8_t* data, int length) {
  if (!info || !peerConfigured || memcmp(info->src_addr, PEER_MAC, 6) != 0) {
    return;
  }

  StatusPacket packet{};
  if (peer::decodeStatus(data, length, packet)) {
    portENTER_CRITICAL(&packetMux);
    pendingPacket = packet;
    packetPending = true;
    portEXIT_CRITICAL(&packetMux);
  } else {
    EmojiPacket emoji{};
    if (peer::decodeEmoji(data, length, emoji)) {
      portENTER_CRITICAL(&packetMux);
      pendingEmojiPacket = emoji;
      emojiPacketPending = true;
      portEXIT_CRITICAL(&packetMux);
    } else {
      TimePacket clock{};
      if (peer::decodeTime(data, length, clock)) {
        portENTER_CRITICAL(&packetMux);
        pendingTimePacket = clock;
        pendingTimeFromPc = false;
        timePacketPending = true;
        portEXIT_CRITICAL(&packetMux);
      }
    }
  }
}

void relayTime() {
  const time_t epoch = time(nullptr);
  if (!timeFromPc || !peerConfigured || !clockIsKnown(epoch)) {
    return;
  }
  const auto& config = quietHours.config();
  const TimePacket packet{
      peer::TIME_MAGIC, static_cast<uint32_t>(epoch),
      config.startMinute, config.endMinute, config.wakeSeconds, 0};
  lastTimeRelayAt = millis();
  const esp_err_t result =
      esp_now_send(PEER_MAC, reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
  if (result != ESP_OK) {
    Serial.printf("Time relay failed: %s\n", esp_err_to_name(result));
  }
}

void updateTimeSync() {
  TimePacket packet{};
  portENTER_CRITICAL(&packetMux);
  const bool received = timePacketPending;
  const bool fromPc = pendingTimeFromPc;
  if (received) {
    packet = pendingTimePacket;
    timePacketPending = false;
  }
  portEXIT_CRITICAL(&packetMux);

  if (received) {
    const time_t previous = time(nullptr);
    const int64_t difference = static_cast<int64_t>(previous) - packet.unixSeconds;
    const bool adjust = fromPc || !clockIsKnown(previous) || difference < -2 || difference > 2;
    if (adjust) {
      const timeval clock{static_cast<time_t>(packet.unixSeconds), 0};
      if (settimeofday(&clock, nullptr) != 0) {
        Serial.println("Could not set the clock");
        return;
      }
    }
    const auto old = quietHours.config();
    const quiet_hours::Config config{
        packet.quietStartMinute, packet.quietEndMinute, packet.wakeSeconds};
    const bool changed = old.startMinute != config.startMinute || old.endMinute != config.endMinute
        || old.wakeSeconds != config.wakeSeconds;
    quietHours.setConfig(config);
    if (changed) {
      preferences.putUShort("quietStart", config.startMinute);
      preferences.putUShort("quietEnd", config.endMinute);
      preferences.putUShort("wakeSecs", config.wakeSeconds);
    }
    if (adjust || changed) {
      tm local{};
      const time_t epoch = time(nullptr);
      quiet_hours::localTime(epoch, local);
      char stamp[40];
      strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S %Z", &local);
      Serial.printf("CLOCK synced from %s: %s; quiet %02u:%02u-%02u:%02u; wake %us\n",
                    fromPc ? "PC" : "peer", stamp,
                    config.startMinute / 60, config.startMinute % 60,
                    config.endMinute / 60, config.endMinute % 60, config.wakeSeconds);
    }
    if (fromPc) {
      timeFromPc = true;
      relayTime();
    }
  }
  if (timeFromPc && millis() - lastTimeRelayAt >= TIME_RELAY_MS) {
    relayTime();
  }
}

void updatePeerLink() {
  StatusPacket packet{};
  EmojiPacket emoji{};
  portENTER_CRITICAL(&packetMux);
  const bool received = packetPending;
  const bool receivedEmoji = emojiPacketPending;
  if (received) {
    packet = pendingPacket;
    packetPending = false;
  }
  if (receivedEmoji) {
    emoji = pendingEmojiPacket;
    emojiPacketPending = false;
  }
  portEXIT_CRITICAL(&packetMux);

  const uint32_t now = millis();
  if (received || receivedEmoji) {
    if (!peerOnline) {
      Serial.println("ESP-NOW peer online");
      peerOnline = true;
      statusChanged = true;
    }
    lastPeerSeenAt = now;
  }
  if (received) {
    if (!peerStatusReceived || packet.revision > partnerRevision) {
      const bool changed = partnerRevision != packet.revision || partnerBusy != (packet.busy != 0);
      partnerRevision = packet.revision;
      partnerBusy = packet.busy != 0;
      peerStatusReceived = true;
      if (changed) {
        saveStatus();
      }
      Serial.printf("PARTNER status: %s (revision %lu)\n", partnerBusy ? "BUSY" : "FREE",
                    static_cast<unsigned long>(partnerRevision));
      statusChanged = true;
    }
  }
  if (receivedEmoji && (!emojiReceived || emoji.messageId != lastEmojiId)) {
    emojiReceived = true;
    lastEmojiId = emoji.messageId;
    const Emoji receivedType = static_cast<Emoji>(emoji.emoji);
    if (backlightLit) {
      displayedEmoji = receivedType;
      emojiStartedAt = now;
      animatedButton = -1;
      statusChanged = true;
    }
    Serial.printf("EMOJI received: %s%s\n", receivedType == Emoji::Smiley ? "SMILEY" : "HEART",
                  backlightLit ? "" : " (screen asleep)");
  }
  if (peerOnline && now - lastPeerSeenAt >= PEER_TIMEOUT_MS) {
    peerOnline = false;
    peerStatusReceived = false;
    statusChanged = true;
    Serial.println("ESP-NOW peer offline");
  }
  if (peerConfigured && now - lastStatusSentAt >= STATUS_HEARTBEAT_MS) {
    sendStatus();
  }
}
#endif

void updateEmojiDisplay() {
  if (displayedEmoji != Emoji::None && millis() - emojiStartedAt >= EMOJI_DISPLAY_MS) {
    displayedEmoji = Emoji::None;
    statusChanged = true;
  }
}

#ifndef CYD_STATUS_ONLY
void emitButton(uint8_t buttonId) {
#ifdef CYD_EMULATOR
  Serial.printf("EMU action: button %u\n", buttonId);
  return;
#else
  if (!buttonCharacteristic) {
    return;
  }
  buttonCharacteristic->setValue(&buttonId, 1);
  buttonCharacteristic->notify();
  Serial.printf("BLE action: button %u\n", buttonId);
#endif
}
#endif

void activateButton(uint8_t index) {
  animateAction(index);
#if defined(CYD_CUSTOM_ACTIONS) || defined(CYD_STATUS_ONLY)
  if (index >= 2) {
    sendEmoji(index == 2 ? Emoji::Smiley : Emoji::Heart);
    return;
  }
#endif
#ifndef CYD_STATUS_ONLY
  emitButton(index + 1);
#endif
}

#ifndef CYD_EMULATOR
#ifndef CYD_STATUS_ONLY
class TimeCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
    const auto value = characteristic->getValue();
    TimePacket packet{};
    if (!peer::decodeTime(reinterpret_cast<const uint8_t*>(value.data()), value.size(), packet)) {
      Serial.println("Rejected invalid clock packet");
      return;
    }
    portENTER_CRITICAL(&packetMux);
    pendingTimePacket = packet;
    pendingTimeFromPc = true;
    timePacketPending = true;
    portEXIT_CRITICAL(&packetMux);
  }
};

class BleServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo&) override {
    bleConnected = true;
    statusChanged = true;
  }

  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    bleConnected = false;
    statusChanged = true;
    NimBLEDevice::startAdvertising();
  }
};

void setupBluetooth() {
  NimBLEDevice::init(DEVICE_NAME);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(new BleServerCallbacks());
  NimBLEService* service = server->createService(BLE_SERVICE_UUID);
  buttonCharacteristic = service->createCharacteristic(
      BLE_BUTTON_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* clockCharacteristic = service->createCharacteristic(
      BLE_TIME_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE);
  clockCharacteristic->setCallbacks(new TimeCallbacks());
  service->start();

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(BLE_SERVICE_UUID);
  advertising->setName(DEVICE_NAME);
  advertising->start();
}
#endif

void setupEspNow() {
  peerConfigured = !macIsUnconfigured(PEER_MAC);
  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    peerConfigured = false;
    Serial.println("ESP-NOW initialization failed");
    return;
  }
  esp_now_register_recv_cb(onReceive);

  if (peerConfigured) {
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, PEER_MAC, 6);
    peer.channel = ESPNOW_CHANNEL;
    peer.encrypt = false;
    if (esp_now_add_peer(&peer) != ESP_OK) {
      Serial.println("Could not add ESP-NOW peer");
      peerConfigured = false;
      return;
    }
  }
}
#endif

void handleTouch() {
  const uint32_t now = millis();
  int32_t x;
  int32_t y;
  if (!display.getTouch(&x, &y)) {
    if (now - lastTouchSeenAt >= TOUCH_RELEASE_MS) {
      touchHeld = false;
    }
    return;
  }
  lastTouchSeenAt = now;
  if (touchHeld) {
    return;
  }
  touchHeld = true;
  if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) {
    return;
  }
#ifdef CYD_EMULATOR
  Serial.printf("EMU touch: %ld, %ld\n", static_cast<long>(x), static_cast<long>(y));
#endif
  if (quietHours.touch(now)) {
    applyBacklight();
    return;
  }
  if (displayedEmoji != Emoji::None) {
    displayedEmoji = Emoji::None;
    statusChanged = true;
    return;
  }
  if (x >= STATUS_LEFT && x < STATUS_LEFT + STATUS_WIDTH && y >= MY_TOP && y < MY_TOP + MY_HEIGHT) {
    setMyBusy(!myBusy);
    return;
  }

#ifdef CYD_STATUS_ONLY
  constexpr uint8_t firstButton = 2;
#else
  constexpr uint8_t firstButton = 0;
#endif
  for (uint8_t index = firstButton; index < 4; ++index) {
    const ButtonRect rect = actionRect(index);
    if (x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height) {
      activateButton(index);
      return;
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(21, OUTPUT);
  digitalWrite(21, LOW);
  quiet_hours::configureTimezone();

  display.init();
  digitalWrite(21, LOW);
#ifdef CYD_EMULATOR
  display.beginTouch();
#endif
  display.setRotation(1);
  display.setBrightness(255);
  display.setTextFont(1);

  preferences.begin("cyd-deck", false);
  myBusy = preferences.getBool("myBusy", false);
  myRevision = preferences.getUInt("myRevision", 0);
  partnerBusy = preferences.getBool("partnerBusy", false);
  partnerRevision = preferences.getUInt("partnerRevision", 0);
  quiet_hours::Config config;
  config.startMinute = preferences.getUShort("quietStart", config.startMinute);
  config.endMinute = preferences.getUShort("quietEnd", config.endMinute);
  config.wakeSeconds = preferences.getUShort("wakeSecs", config.wakeSeconds);
  quietHours.setConfig(config);

  #ifndef CYD_EMULATOR
  setupEspNow();
#ifndef CYD_STATUS_ONLY
  setupBluetooth();
#endif
  #endif
  drawScreen();
  updateBacklight();
  delay(250);
  sendStatus();

#ifdef CYD_EMULATOR
  Serial.println("CYD emulator firmware ready; radio intentionally disabled");
#else
  Serial.print("CYD Wi-Fi MAC: ");
  Serial.println(WiFi.macAddress());
#endif
}

void loop() {
#ifndef CYD_EMULATOR
  updateTimeSync();
#endif
  updateBacklight();
  handleTouch();
  updateActionAnimation();
#ifndef CYD_EMULATOR
  updatePeerLink();
#endif
  updateEmojiDisplay();
  if (statusChanged) {
    statusChanged = false;
    if (backlightLit) {
      drawScreen();
    }
  }
  delay(5);
}
