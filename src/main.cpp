#include <Arduino.h>
#ifdef CYD_EMULATOR
#include <TFT_eSPI.h>
#else
#include <LovyanGFX.hpp>
#endif
#include <Preferences.h>
#ifndef CYD_EMULATOR
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#endif

#include "config.h"

namespace {

constexpr uint16_t SCREEN_WIDTH = 320;
constexpr uint16_t SCREEN_HEIGHT = 240;
constexpr uint16_t DECK_WIDTH = 160;
constexpr uint32_t ESP_NOW_MAGIC = 0x44594344;
constexpr uint16_t TOUCH_DEBOUNCE_MS = 350;
constexpr char BLE_SERVICE_UUID[] = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1000";
constexpr char BLE_BUTTON_UUID[] = "3f8a1c90-8bbd-4c4f-a6bc-26b0e8ab1001";

struct StatusPacket {
  uint32_t magic;
  uint32_t revision;
  uint8_t busy;
};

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
    panelConfig.rgb_order = true;
    panel_.config(panelConfig);

    auto touchConfig = touch_.config();
    touchConfig.spi_host = SPI2_HOST;
    touchConfig.freq = 2500000;
    touchConfig.pin_sclk = 25;
    touchConfig.pin_mosi = 32;
    touchConfig.pin_miso = 39;
    touchConfig.pin_cs = 33;
    touchConfig.pin_int = 36;
    touch_.config(touchConfig);
    panel_.setTouch(&touch_);

    setPanel(&panel_);
  }

private:
  lgfx::Bus_SPI bus_;
  lgfx::Panel_ILI9341 panel_;
  lgfx::Touch_XPT2046 touch_;
};
#endif

const char* const ACTION_LABELS[4] = {"ChatGPT", "Claude", "Writing Desk", "Screenshot"};
const uint16_t ACTION_COLORS[4] = {TFT_DARKGREEN, TFT_ORANGE, TFT_PURPLE, TFT_BLUE};

CydDisplay display;
Preferences preferences;
#ifndef CYD_EMULATOR
NimBLECharacteristic* buttonCharacteristic = nullptr;
#endif
bool myBusy = false;
bool partnerBusy = false;
bool peerConfigured = false;
#ifndef CYD_EMULATOR
bool bleConnected = false;
#endif
uint32_t myRevision = 0;
uint32_t partnerRevision = 0;
uint32_t lastTouchAt = 0;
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

uint16_t blendColor(uint16_t base) {
  return base;
}

void drawCenteredText(const String& text, int16_t x, int16_t y, int16_t width, uint8_t textSize) {
  display.setTextDatum(MC_DATUM);
  display.setTextSize(textSize);
  display.drawString(text, x + width / 2, y);
  display.setTextDatum(TL_DATUM);
}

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

void drawScreen() {
  display.fillScreen(TFT_BLACK);
  display.setTextColor(TFT_WHITE, TFT_BLACK);

  constexpr int16_t margin = 8;
  constexpr int16_t gap = 6;
  constexpr int16_t tileWidth = (DECK_WIDTH - (margin * 2) - gap) / 2;
  constexpr int16_t tileHeight = 103;

  for (uint8_t index = 0; index < 4; ++index) {
    const int16_t column = index % 2;
    const int16_t row = index / 2;
    const int16_t x = margin + column * (tileWidth + gap);
    const int16_t y = margin + row * (tileHeight + gap);
    display.fillRoundRect(x, y, tileWidth, tileHeight, 8, blendColor(ACTION_COLORS[index]));
    display.setTextColor(TFT_WHITE);
    drawCenteredText(String(index + 1), x, y + 34, tileWidth, 3);
    if (index == 2) {
      drawCenteredLines("WRITING", "DESK", x, y + 73, tileWidth, 1);
    } else {
      drawCenteredText(ACTION_LABELS[index], x, y + 73, tileWidth, 1);
    }
  }

  display.drawFastVLine(DECK_WIDTH, 0, SCREEN_HEIGHT, TFT_DARKGREY);
  const uint16_t partnerColor = partnerBusy ? TFT_RED : TFT_DARKGREEN;
  display.fillRoundRect(171, 8, 137, 94, 12, partnerColor);
  display.setTextColor(TFT_WHITE);
  drawCenteredLines("PARTNER", "STATUS", 171, 25, 137, 1);
  drawCenteredText(partnerBusy ? "BUSY" : "FREE", 171, 61, 137, 3);

  const uint16_t myColor = myBusy ? TFT_RED : TFT_DARKGREEN;
  display.fillRoundRect(171, 110, 137, 102, 12, myColor);
  display.setTextColor(TFT_WHITE);
  drawCenteredLines("MY", "STATUS", 171, 130, 137, 1);
  drawCenteredText(myBusy ? "BUSY" : "FREE", 171, 164, 137, 3);
  drawCenteredText("tap to change", 171, 198, 137, 1);

  display.fillRect(0, 221, SCREEN_WIDTH, 19, TFT_BLACK);
  display.setTextSize(1);
  display.setTextColor(peerConfigured ? TFT_GREEN : TFT_YELLOW);
#ifdef CYD_EMULATOR
  display.drawString("RADIO OFF (EMU)", 8, 226);
#else
  display.drawString(peerConfigured ? "PAIR OK" : "SET PEER MAC", 8, 226);
#endif
#ifndef CYD_EMULATOR
  display.setTextColor(bleConnected ? TFT_CYAN : TFT_DARKGREY);
  display.drawRightString(bleConnected ? "BLE CONNECTED" : "BLE READY", 312, 226);
#else
  display.setTextColor(TFT_DARKGREY);
  display.setTextDatum(MR_DATUM);
  display.drawString("TOUCH + DISPLAY", 312, 226);
  display.setTextDatum(TL_DATUM);
#endif
  display.setTextColor(TFT_WHITE);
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

  const StatusPacket packet = {
      ESP_NOW_MAGIC, myRevision, static_cast<uint8_t>(myBusy ? 1 : 0)};
  const esp_err_t result = esp_now_send(PEER_MAC, reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
  if (result != ESP_OK) {
    Serial.printf("ESP-NOW send failed: %s\n", esp_err_to_name(result));
  }
#endif
}

void setMyBusy(bool nextBusy) {
  if (nextBusy == myBusy) {
    return;
  }

  myBusy = nextBusy;
  ++myRevision;
  saveStatus();
  drawScreen();
  sendStatus();
}

#ifndef CYD_EMULATOR
void onReceive(const esp_now_recv_info_t*, const uint8_t* data, int length) {
  if (length != sizeof(StatusPacket)) {
    return;
  }

  StatusPacket packet;
  memcpy(&packet, data, sizeof(packet));
  if (packet.magic != ESP_NOW_MAGIC || packet.revision <= partnerRevision) {
    return;
  }

  partnerRevision = packet.revision;
  partnerBusy = packet.busy != 0;
  saveStatus();
  statusChanged = true;
}
#endif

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

#ifndef CYD_EMULATOR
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
  service->start();

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(BLE_SERVICE_UUID);
  advertising->setName(DEVICE_NAME);
  advertising->start();
}

void setupEspNow() {
  peerConfigured = !macIsUnconfigured(PEER_MAC);
  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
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
  if (now - lastTouchAt < TOUCH_DEBOUNCE_MS) {
    return;
  }

  int32_t x;
  int32_t y;
  if (!display.getTouch(&x, &y) || x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) {
    return;
  }
#ifdef CYD_EMULATOR
  Serial.printf("EMU touch: %ld, %ld\n", static_cast<long>(x), static_cast<long>(y));
#endif
  lastTouchAt = now;

  if (x >= 171 && y >= 110 && y < 212) {
    setMyBusy(!myBusy);
    return;
  }

  constexpr int16_t midpoint = DECK_WIDTH / 2;
  const uint8_t column = x < midpoint ? 0 : 1;
  const uint8_t row = y < (SCREEN_HEIGHT - 21) / 2 ? 0 : 1;
  emitButton(row * 2 + column + 1);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);

  display.init();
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

  #ifndef CYD_EMULATOR
  setupEspNow();
  setupBluetooth();
  #endif
  drawScreen();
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
  handleTouch();
  if (statusChanged) {
    statusChanged = false;
    drawScreen();
  }
  delay(5);
}
