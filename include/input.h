// Rotary encoder with a push button, and the MODE button
#pragma once
#include <Arduino.h>

namespace Input {

void begin();

// Detents turned since the last call: positive is clockwise
int encoderDelta();

// True once per press
bool encoderPressed();
bool modePressed();

}  // namespace Input
