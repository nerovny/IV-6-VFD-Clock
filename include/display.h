// IV-6 VFD driver: six CD4511 BCD latches, selected one by one by a CD4017 counter.
// Only the digits 0..9 and a blank can be shown.
#pragma once
#include <Arduino.h>

namespace Display {

const uint8_t BLANK = 0x0F;

void begin();

// Six BCD codes, left to right. Any code above 9 blanks the tube.
// The tubes are static, so nothing is sent if the content did not change.
void setDigits(const uint8_t digits[6]);

// HH:MM:SS style output. A value of 100 or more blanks the pair.
void showPairs(unsigned high, unsigned mid, unsigned low);

// Right-aligned number, blank on the left, at least minDigits digits are shown.
void showNumber(uint32_t value, uint8_t minDigits = 1);

void blank();
void setColon(bool on);
void setBrightness(uint8_t level);   // 0..255

// The 00..99 startup counter
void startupRoll();

}  // namespace Display
