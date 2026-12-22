/********************************************************************************
  * IV-6 VFD Clock, ESP32 firmware
  * Original STM32 firmware and hardware: A. Nerovny
  *
  * The clock is set up from the Android app over BLE (see android/ and README.md),
  * WiFi is used for NTP and for the numbers downloaded from the network.
  *******************************************************************************/

#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <esp_timer.h>
#include "config.h"
#include "display.h"
#include "buzzer.h"
#include "input.h"
#include "settings.h"
#include "timekeeper.h"
#include "net.h"
#include "ble_link.h"

using Settings::cfg;

// ---------------------------------------------------------------- state

enum UiState { UI_NORMAL, UI_SET_HOUR, UI_SET_MINUTE, UI_SET_SECOND };
enum RingSource { RING_ALARM, RING_TIMER };

// Display pages: the clock, the date, then one page per ticker
static const int PAGE_CLOCK = 0;
static const int PAGE_DATE = 1;
static const int PAGE_TICKER = 2;

static const uint32_t MANUAL_PAGE_MS = 6000;     // a page chosen with the MODE button
static const uint32_t SET_TIMEOUT_MS = 30000;    // leave the time setting when idle
static const uint32_t TICKER_LABEL_MS = 700;     // the ticker number is shown first
static const uint32_t ALARM_RING_MS = 180000;
static const uint32_t TIMER_RING_MS = 60000;
static const uint32_t SAVE_DELAY_MS = 3000;

struct Timer {
	bool running = false;
	uint64_t endMs = 0;
	uint32_t duration = 0;   // seconds
};

static UiState uiState = UI_NORMAL;
static uint32_t uiInputMs = 0;
static int setHour, setMinute, setSecond;

static Timer timers[MAX_TIMERS];

static bool ringing = false;
static RingSource ringSource = RING_ALARM;
static uint32_t ringStartMs = 0;

static int manualPage = PAGE_CLOCK;
static uint32_t manualPageMs = 0;
static bool manualActive = false;

static long lastMinute = -1;
static bool savePending = false;
static uint32_t saveAtMs = 0;

static uint64_t uptimeMs() {
	return (uint64_t)(esp_timer_get_time() / 1000);
}

static void saveLater() {
	savePending = true;
	saveAtMs = millis() + SAVE_DELAY_MS;
}

static bool isNight(const struct tm& lt) {
	if (!cfg.nightEn || cfg.nightFrom == cfg.nightTo) return false;
	const int m = lt.tm_hour * 60 + lt.tm_min;
	if (cfg.nightFrom < cfg.nightTo) return m >= cfg.nightFrom && m < cfg.nightTo;
	return m >= cfg.nightFrom || m < cfg.nightTo;
}

// ---------------------------------------------------------------- alarms and timers

static void startRing(RingSource source) {
	ringing = true;
	ringSource = source;
	ringStartMs = millis();
	Buzzer::startAlarm();
}

static void stopRing() {
	if (!ringing) return;
	ringing = false;
	Buzzer::stop();
}

static void checkAlarms(const struct tm& lt) {
	if (!Timekeeper::valid()) return;
	const long minute = (long)((Timekeeper::nowUtc() + (time_t)cfg.tz * 60) / 60);
	if (minute == lastMinute) return;
	lastMinute = minute;

	const uint8_t dayBit = 1 << ((lt.tm_wday + 6) % 7);   // bit0 = Monday
	bool ring = false;
	for (int i = 0; i < cfg.nAlarms; i++) {
		Alarm& a = cfg.alarms[i];
		if (!a.en || a.h != lt.tm_hour || a.m != lt.tm_min) continue;
		if (a.days == 0) {
			Settings::lock();
			a.en = false;   // a one-shot alarm
			Settings::unlock();
			saveLater();
			ring = true;
		} else if (a.days & dayBit) {
			ring = true;
		}
	}
	if (ring) startRing(RING_ALARM);
	else if (cfg.chime && lt.tm_min == 0 && !ringing && !isNight(lt)) Buzzer::beep(1500, 120);
}

static void checkTimers() {
	const uint64_t now = uptimeMs();
	for (Timer& t : timers) {
		if (t.running && now >= t.endMs) {
			t.running = false;
			startRing(RING_TIMER);
		}
	}
	if (ringing) {
		const uint32_t limit = ringSource == RING_ALARM ? ALARM_RING_MS : TIMER_RING_MS;
		if (millis() - ringStartMs > limit) stopRing();
	}
}

// Seconds left on the timer that ends first, -1 when none is running
static long nearestTimerLeft() {
	const uint64_t now = uptimeMs();
	long best = -1;
	for (const Timer& t : timers) {
		if (!t.running) continue;
		const long left = (long)((t.endMs - now + 999) / 1000);
		if (best < 0 || left < best) best = left;
	}
	return best;
}

// ---------------------------------------------------------------- rendering

static void renderClock(const struct tm& lt) {
	Display::showPairs(lt.tm_hour, lt.tm_min, lt.tm_sec);
	Display::setColon(!cfg.colonBlink || millis() % 1000 < 500);
}

// A number on six tubes. With two decimal places the colon LEDs act as the decimal point: "  92:35".
static void renderValue(double value, int8_t dec) {
	if (value < 0) value = -value;   // there is no minus sign on the tubes
	if (dec < 0) dec = value < 10000 ? 2 : 0;
	double scaled = value * pow(10, dec);
	while (dec > 0 && scaled > 999999.0) {
		scaled /= 10;
		dec--;
	}
	Display::showNumber((uint32_t)(scaled + 0.5), dec + 1);
	Display::setColon(dec == 2);
}

static void renderPage(int page, uint32_t elapsedMs, const struct tm& lt) {
	if (page == PAGE_DATE) {
		Display::showPairs(lt.tm_mday, lt.tm_mon + 1, lt.tm_year % 100);
		Display::setColon(true);
		return;
	}
	if (page >= PAGE_TICKER) {
		const int index = page - PAGE_TICKER;
		const TickerState s = Net::ticker(index);
		if (elapsedMs < TICKER_LABEL_MS || !s.valid) {
			// The ticker number in the leftmost tube; it stays there while there is no value yet
			const uint8_t d[6] = {(uint8_t)(index + 1), Display::BLANK, Display::BLANK,
			                      Display::BLANK, Display::BLANK, Display::BLANK};
			Display::setDigits(d);
			Display::setColon(false);
		} else {
			renderValue(s.value, cfg.tickers[index].dec);
		}
		return;
	}
	renderClock(lt);
}

// The automatic rotation: infoEvery seconds of clock, then every info page for infoFor seconds
static int autoPage(uint32_t& elapsedMs) {
	elapsedMs = 0;
	if (cfg.infoEvery == 0) return PAGE_CLOCK;

	int pages[MAX_TICKERS + 1];
	int n = 0;
	if (cfg.showDate) pages[n++] = PAGE_DATE;
	for (int i = 0; i < cfg.nTickers; i++) {
		if (Net::ticker(i).valid) pages[n++] = PAGE_TICKER + i;
	}
	if (n == 0) return PAGE_CLOCK;

	const uint64_t clockMs = (uint64_t)cfg.infoEvery * 1000;
	const uint64_t pageMs = (uint64_t)cfg.infoFor * 1000;
	const uint64_t pos = uptimeMs() % (clockMs + n * pageMs);
	if (pos < clockMs) return PAGE_CLOCK;
	elapsedMs = (uint32_t)((pos - clockMs) % pageMs);
	return pages[(pos - clockMs) / pageMs];
}

static void render(const struct tm& lt) {
	uint32_t key;
	if (BleLink::passkey(key)) {
		Display::showNumber(key, 6);
		Display::setColon(false);
		return;
	}

	if (ringing) {
		if (millis() % 500 < 250) {
			if (ringSource == RING_TIMER) Display::showPairs(0, 0, 0);
			else Display::showPairs(lt.tm_hour, lt.tm_min, lt.tm_sec);
		} else {
			Display::blank();
		}
		Display::setColon(true);
		return;
	}

	switch (uiState) {
		case UI_SET_HOUR:
			Display::showPairs(setHour, 100, 100);
			Display::setColon(false);
			return;
		case UI_SET_MINUTE:
			Display::showPairs(setHour, setMinute, 100);
			Display::setColon(false);
			return;
		case UI_SET_SECOND:
			Display::showPairs(setHour, setMinute, setSecond);
			Display::setColon(false);
			return;
		default:
			break;
	}

	if (manualActive) {
		const uint32_t elapsed = millis() - manualPageMs;
		if (elapsed < MANUAL_PAGE_MS) {
			renderPage(manualPage, elapsed, lt);
			return;
		}
		manualActive = false;
		manualPage = PAGE_CLOCK;
	}

	const long left = nearestTimerLeft();
	if (left >= 0) {
		Display::showPairs(left / 3600, (left / 60) % 60, left % 60);
		Display::setColon(true);
		return;
	}

	uint32_t elapsed;
	const int page = autoPage(elapsed);
	renderPage(page, elapsed, lt);
}

// ---------------------------------------------------------------- buttons and the encoder

static int stepValue(int value, int delta, int max) {
	return constrain(value + delta, 0, max);
}

static void showPageNow(int page) {
	manualPage = page;
	manualPageMs = millis();
	manualActive = page != PAGE_CLOCK;
}

static void handleInput(const struct tm& lt) {
	const int delta = Input::encoderDelta();
	const bool press = Input::encoderPressed();
	const bool mode = Input::modePressed();
	if (!delta && !press && !mode) {
		if (uiState != UI_NORMAL && millis() - uiInputMs > SET_TIMEOUT_MS) uiState = UI_NORMAL;
		return;
	}
	uiInputMs = millis();

	// Anything silences the alarm
	if (ringing) {
		stopRing();
		return;
	}

	switch (uiState) {
		case UI_NORMAL:
			if (press) {
				setHour = lt.tm_hour;
				setMinute = lt.tm_min;
				setSecond = lt.tm_sec;
				uiState = UI_SET_HOUR;
			} else if (mode) {
				// clock -> date -> ticker 1 -> ... -> clock
				int next = manualActive ? manualPage + 1 : PAGE_DATE;
				if (next >= PAGE_TICKER + cfg.nTickers) next = PAGE_CLOCK;
				showPageNow(next);
			} else if (delta) {
				uint8_t& level = isNight(lt) ? cfg.nightBright : cfg.bright;
				level = constrain((int)level + delta * 12, 4, 255);
				saveLater();
			}
			break;
		case UI_SET_HOUR:
			setHour = stepValue(setHour, delta, 23);
			if (press) uiState = UI_SET_MINUTE;
			if (mode) uiState = UI_NORMAL;
			break;
		case UI_SET_MINUTE:
			setMinute = stepValue(setMinute, delta, 59);
			if (press) uiState = UI_SET_SECOND;
			if (mode) uiState = UI_NORMAL;
			break;
		case UI_SET_SECOND:
			setSecond = stepValue(setSecond, delta, 59);
			if (mode) uiState = UI_NORMAL;
			if (press) {
				struct tm t = lt;   // keep the date
				t.tm_hour = setHour;
				t.tm_min = setMinute;
				t.tm_sec = setSecond;
				Timekeeper::setUtc(Timekeeper::localToUtc(&t, cfg.tz));
				lastMinute = -1;
				uiState = UI_NORMAL;
			}
			break;
	}
}

// ---------------------------------------------------------------- app protocol

static void fillStatus(JsonObject r) {
	r["fw"] = FW_VERSION;
	r["t"] = (long long)Timekeeper::nowUtc();
	r["valid"] = Timekeeper::valid();
	r["tz"] = cfg.tz;
	r["ring"] = ringing;

	const bool wifi = WiFi.status() == WL_CONNECTED;
	r["wifi"] = wifi;
	if (wifi) {
		r["ip"] = WiFi.localIP().toString();
		r["rssi"] = WiFi.RSSI();
	}

	JsonArray tick = r["tick"].to<JsonArray>();
	for (int i = 0; i < cfg.nTickers; i++) {
		const TickerState s = Net::ticker(i);
		JsonObject o = tick.add<JsonObject>();
		o["ok"] = s.valid;
		o["err"] = s.err;
		if (s.valid) {
			o["v"] = s.value;
			o["age"] = (millis() - s.updatedMs) / 1000;
		}
	}

	const uint64_t now = uptimeMs();
	JsonArray tmr = r["tmr"].to<JsonArray>();
	for (const Timer& t : timers) {
		JsonObject o = tmr.add<JsonObject>();
		o["left"] = t.running ? (uint32_t)((t.endMs - now + 999) / 1000) : 0;
		o["dur"] = t.duration;
	}
}

static void applySettings(JsonObjectConst in) {
	char oldSsid[sizeof(cfg.ssid)], oldPass[sizeof(cfg.pass)], oldNtp[sizeof(cfg.ntp)];
	strcpy(oldSsid, cfg.ssid);
	strcpy(oldPass, cfg.pass);
	strcpy(oldNtp, cfg.ntp);

	Settings::fromJson(in);
	Settings::save();
	savePending = false;
	lastMinute = -1;   // alarms may have changed inside the current minute

	if (strcmp(oldSsid, cfg.ssid) || strcmp(oldPass, cfg.pass) || strcmp(oldNtp, cfg.ntp)) {
		Net::applyWifi();
	}
	if (!in["tickers"].isNull()) Net::refreshTickers();
}

static void handleCommand(const String& line) {
	JsonDocument req;
	JsonDocument res;
	JsonObject r = res.to<JsonObject>();

	if (deserializeJson(req, line) != DeserializationError::Ok) {
		r["ok"] = false;
		r["error"] = "bad json";
	} else {
		const String cmd = req["cmd"] | "";
		r["id"] = req["id"];
		r["ok"] = true;

		if (cmd == "status") {
			fillStatus(r);
		} else if (cmd == "get") {
			Settings::toJson(r["cfg"].to<JsonObject>(), false);
		} else if (cmd == "set") {
			applySettings(req["cfg"].as<JsonObjectConst>());
			Settings::toJson(r["cfg"].to<JsonObject>(), false);
		} else if (cmd == "time") {
			const long long t = req["t"] | 0LL;
			if (!req["tz"].isNull()) {
				cfg.tz = constrain(req["tz"].as<int>(), -720, 840);
				saveLater();
			}
			if (t > 0) Timekeeper::setUtc((time_t)t);
			lastMinute = -1;
			fillStatus(r);
		} else if (cmd == "timer") {
			const int i = req["i"] | -1;
			const uint32_t sec = req["sec"] | 0;
			if (i < 0 || i >= MAX_TIMERS || sec > 359999) {
				r["ok"] = false;
				r["error"] = "bad timer";
			} else {
				timers[i].running = sec > 0;
				timers[i].duration = sec;
				timers[i].endMs = uptimeMs() + (uint64_t)sec * 1000;
				fillStatus(r);
			}
		} else if (cmd == "stop") {
			stopRing();
		} else if (cmd == "beep") {
			Buzzer::beep(2000, 150);
		} else if (cmd == "show") {
			// 0 = date, 1.. = ticker number
			const int n = req["n"] | 0;
			showPageNow(n <= 0 ? PAGE_DATE : PAGE_TICKER + min(n, (int)MAX_TICKERS) - 1);
		} else {
			r["ok"] = false;
			r["error"] = "unknown cmd";
		}
	}

	String out;
	serializeJson(res, out);
	BleLink::send(out);
}

// ---------------------------------------------------------------- setup and loop

void setup() {
	Serial.begin(115200);
	Display::begin();
	Buzzer::begin();
	Input::begin();
	Settings::begin();
	Display::setBrightness(cfg.bright);
	Timekeeper::begin();
	Display::startupRoll();
	Net::begin();
	BleLink::begin();
	log_i("VFD clock %s started", FW_VERSION);
}

void loop() {
	Buzzer::update();
	Timekeeper::update();

	String line;
	while (BleLink::receive(line)) handleCommand(line);

	struct tm lt;
	Timekeeper::localTime(cfg.tz, &lt);

	handleInput(lt);
	checkAlarms(lt);
	checkTimers();
	Display::setBrightness(isNight(lt) ? cfg.nightBright : cfg.bright);
	render(lt);

	if (savePending && (int32_t)(millis() - saveAtMs) >= 0) {
		savePending = false;
		Settings::save();
	}
	delay(5);
}
