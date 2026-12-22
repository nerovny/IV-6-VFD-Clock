// WiFi connection and the background task that downloads the ticker values
#pragma once
#include <Arduino.h>

struct TickerState {
	double value = 0;
	bool valid = false;      // a value has been received at least once
	int16_t err = 0;         // 0 = ok, HTTP status or a negative client error, -100 = no value at the JSON path
	uint32_t updatedMs = 0;  // millis() of the last good value
};

namespace Net {

void begin();
void applyWifi();        // (re)connect with the credentials from the settings
void refreshTickers();   // download everything again as soon as possible
TickerState ticker(int index);

}  // namespace Net
