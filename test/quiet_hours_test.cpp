#include <assert.h>
#include <limits.h>

#include "quiet_hours.h"

int main() {
  quiet_hours::Controller screen;
  screen.update(false, 12 * 60, 0);
  assert(!screen.isOn());
  assert(screen.touch(100));
  screen.update(false, 12 * 60, 120099);
  assert(screen.isOn());
  screen.update(false, 12 * 60, 120100);
  assert(!screen.isOn());

  screen.update(true, 21 * 60 + 59, 200000);
  assert(screen.isOn());
  screen.update(true, 22 * 60, 200001);
  assert(!screen.isOn());
  assert(screen.touch(200002));
  assert(!screen.touch(210000));
  screen.setConfig(screen.config());
  screen.update(true, 23 * 60, 329999);
  assert(screen.isOn());
  screen.update(true, 23 * 60, 330000);
  assert(!screen.isOn());
  screen.update(true, 6 * 60 + 59, 400000);
  assert(!screen.isOn());
  screen.update(true, 7 * 60, 400001);
  assert(screen.isOn());

  screen.setConfig({9 * 60, 17 * 60, 2});
  screen.update(true, 10 * 60, UINT_MAX - 1000);
  assert(!screen.isOn());
  assert(screen.touch(UINT_MAX - 1000));
  screen.update(true, 10 * 60, 998);
  assert(screen.isOn());
  screen.update(true, 10 * 60, 999);
  assert(!screen.isOn());
  screen.setConfig({0, 0, 120});
  screen.update(true, 0, 1000);
  assert(screen.isOn());

  quiet_hours::configureTimezone("EST5EDT,M3.2.0/2,M11.1.0/2");
  tm local{};
  assert(quiet_hours::localTime(1772953140, local));  // 2026-03-08 06:59 UTC
  assert(local.tm_hour == 1 && local.tm_min == 59 && local.tm_isdst == 0);
  assert(quiet_hours::localTime(1772953200, local));  // 2026-03-08 07:00 UTC
  assert(local.tm_hour == 3 && local.tm_min == 0 && local.tm_isdst > 0);
  assert(quiet_hours::localTime(1793512740, local));  // 2026-11-01 05:59 UTC
  assert(local.tm_hour == 1 && local.tm_min == 59 && local.tm_isdst > 0);
  assert(quiet_hours::localTime(1793512800, local));  // 2026-11-01 06:00 UTC
  assert(local.tm_hour == 1 && local.tm_min == 0 && local.tm_isdst == 0);
}
