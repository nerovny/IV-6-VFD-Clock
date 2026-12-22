// BLE link to the Android app: Nordic UART style service carrying one JSON document per line
#pragma once
#include <Arduino.h>

namespace BleLink {

void begin();

bool connected();

// Next complete line received from the app. Returns false when there is none.
bool receive(String& line);

// Sends the text followed by '\n', split into notifications that fit the MTU
void send(const String& line);

// Pairing passkey to show on the tubes. Returns false when no pairing is in progress.
bool passkey(uint32_t& key);

}  // namespace BleLink
