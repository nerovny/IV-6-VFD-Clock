// System time (UTC) backed by the PCF8563 RTC and synchronised by NTP or by the app
#pragma once
#include <Arduino.h>
#include <time.h>

namespace Timekeeper {

void begin();          // read the RTC into the system clock
void update();         // call it from the main loop: stores fresh NTP time into the RTC
void startNtp(const char* server);

bool valid();          // false until the time is known from the RTC, NTP or the app
time_t nowUtc();
void setUtc(time_t epoch);   // sets the system clock and the RTC

// Local broken-down time for the given offset from UTC, minutes
void localTime(int tzMinutes, struct tm* out);
time_t localToUtc(const struct tm* local, int tzMinutes);

}  // namespace Timekeeper
