#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <time.h>

namespace quiet_hours {

#ifndef CYD_TIMEZONE
#define CYD_TIMEZONE "UTC0"
#endif

#ifndef CYD_QUIET_START_MINUTE
#define CYD_QUIET_START_MINUTE (22 * 60)
#endif
#ifndef CYD_QUIET_END_MINUTE
#define CYD_QUIET_END_MINUTE (7 * 60)
#endif

struct Config {
  uint16_t startMinute = CYD_QUIET_START_MINUTE;
  uint16_t endMinute = CYD_QUIET_END_MINUTE;
  uint16_t wakeSeconds = 120;
};

inline bool validConfig(const Config& config) {
  return config.startMinute < 1440 && config.endMinute < 1440
      && config.wakeSeconds >= 1 && config.wakeSeconds <= 3600;
}

inline bool contains(uint16_t minute, const Config& config) {
  if (config.startMinute == config.endMinute) {
    return false;
  }
  if (config.startMinute < config.endMinute) {
    return minute >= config.startMinute && minute < config.endMinute;
  }
  return minute >= config.startMinute || minute < config.endMinute;
}

inline void configureTimezone(const char* rule = CYD_TIMEZONE) {
#ifdef _WIN32
  _putenv_s("TZ", rule);
  _tzset();
#else
  setenv("TZ", rule, 1);
  tzset();
#endif
}

inline bool localTime(time_t epoch, tm& local) {
#ifdef _WIN32
  return localtime_s(&local, &epoch) == 0;
#else
  return localtime_r(&epoch, &local) != nullptr;
#endif
}

class Controller {
public:
  void setConfig(const Config& config) {
    if (validConfig(config)) {
      config_ = config;
    }
  }

  const Config& config() const { return config_; }
  bool isOn() const { return on_; }
  bool isQuiet() const { return quiet_; }

  void update(bool timeKnown, uint16_t localMinute, uint32_t nowMs) {
    quiet_ = !timeKnown || contains(localMinute, config_);
    if (!quiet_ || (manualWake_ && nowMs - wakeStartedAt_ >= config_.wakeSeconds * 1000UL)) {
      manualWake_ = false;
    }
    on_ = !quiet_ || manualWake_;
  }

  bool touch(uint32_t nowMs) {
    const bool consumed = !on_;
    if (quiet_ || consumed) {
      manualWake_ = true;
      wakeStartedAt_ = nowMs;
    }
    on_ = true;
    return consumed;
  }

private:
  Config config_{};
  bool quiet_ = true;
  bool on_ = false;
  bool manualWake_ = false;
  uint32_t wakeStartedAt_ = 0;
};

}  // namespace quiet_hours
