// Non-blocking buzzer on a LEDC channel
#pragma once
#include <Arduino.h>

namespace Buzzer {

void begin();
void beep(uint32_t frequency, uint32_t durationMs);
void startAlarm();   // repeating "beep-beep-beep-beep ... pause" until stop()
void stop();
void update();       // call it from the main loop

}  // namespace Buzzer
