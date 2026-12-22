// Persistent configuration (NVS), exchanged with the app as JSON
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"

struct Alarm {
	bool en = false;
	uint8_t h = 7;
	uint8_t m = 0;
	uint8_t days = 0;   // bit0 = Monday ... bit6 = Sunday, 0 = ring once and switch off
};

// A number taken from a JSON document on the network
struct Ticker {
	char name[16] = "";
	char url[200] = "";
	char path[64] = "";      // "bitcoin.usd", "Valute.USD.Value", "0.price"; empty = the body is a plain number
	int8_t dec = -1;         // decimal places 0..4, -1 = automatic
	uint16_t every = 10;     // refresh period, minutes
};

struct Config {
	uint8_t bright = 255;
	bool nightEn = false;
	uint8_t nightBright = 40;
	uint16_t nightFrom = 23 * 60;   // minutes from midnight, local time
	uint16_t nightTo = 7 * 60;
	int16_t tz = 180;               // minutes east of UTC
	bool colonBlink = true;
	bool chime = false;             // short beep every hour
	bool showDate = false;          // show DD:MM:YY in the info rotation
	uint16_t infoEvery = 30;        // seconds of clock between the info pages, 0 = never
	uint16_t infoFor = 4;           // seconds per info page
	char ssid[33] = "";
	char pass[65] = "";
	char ntp[48] = "pool.ntp.org";
	uint8_t nAlarms = 0;
	Alarm alarms[MAX_ALARMS];
	uint8_t nTickers = 0;
	Ticker tickers[MAX_TICKERS];
};

namespace Settings {

extern Config cfg;

// cfg is read by the network task too. Hold the lock while changing it
// (and while reading it from any task other than the main loop).
void lock();
void unlock();

void begin();   // load from NVS
void save();

// withSecrets = false leaves the WiFi password out (it is never sent back to the app)
void toJson(JsonObject out, bool withSecrets);

// Merge: only the keys present in the object are changed. Takes the lock itself.
void fromJson(JsonObjectConst in);

}  // namespace Settings
