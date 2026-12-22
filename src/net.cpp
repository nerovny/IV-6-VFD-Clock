#include "net.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "settings.h"
#include "timekeeper.h"

namespace Net {

static const int ERR_NO_VALUE = -100;
static const uint32_t RETRY_MS = 60000;   // after a failed download

static portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
static TickerState states[MAX_TICKERS];
static uint32_t nextFetchMs[MAX_TICKERS];
static volatile bool refreshAll = true;

TickerState ticker(int index) {
	TickerState s;
	if (index < 0 || index >= MAX_TICKERS) return s;
	portENTER_CRITICAL(&stateMux);
	s = states[index];
	portEXIT_CRITICAL(&stateMux);
	return s;
}

static bool isIndex(const String& s) {
	if (s.isEmpty()) return false;
	for (size_t i = 0; i < s.length(); i++) {
		if (!isDigit(s[i])) return false;
	}
	return true;
}

// Walks "a.b.0.c" through the document; with asFilter it builds an ArduinoJson filter instead.
static JsonVariant walkPath(JsonVariant root, const char* path, bool asFilter) {
	JsonVariant cur = root;
	String rest = path;
	while (!rest.isEmpty()) {
		const int dot = rest.indexOf('.');
		const String seg = dot < 0 ? rest : rest.substring(0, dot);
		rest = dot < 0 ? String() : rest.substring(dot + 1);
		if (seg.isEmpty()) continue;

		if (asFilter) {
			// One filter element stands for every element of an array
			if (isIndex(seg)) cur = cur.to<JsonArray>().add<JsonVariant>();
			else cur = cur.to<JsonObject>()[seg].to<JsonVariant>();
		} else {
			if (cur.is<JsonArray>() && isIndex(seg)) cur = cur[seg.toInt()];
			else cur = cur[seg];
		}
	}
	return cur;
}

static bool toNumber(JsonVariant v, double& out) {
	if (v.is<const char*>()) {
		const char* s = v.as<const char*>();
		char* end = nullptr;
		out = strtod(s, &end);
		return end != s;
	}
	if (v.is<double>()) {
		out = v.as<double>();
		return true;
	}
	return false;
}

// Returns 0 or an error code for TickerState::err
static int fetch(const Ticker& t, double& value) {
	const bool https = strncmp(t.url, "https", 5) == 0;
	WiFiClientSecure secure;
	WiFiClient plain;
	// No certificate check: there is no CA store on board, and the numbers are public anyway
	secure.setInsecure();

	HTTPClient http;
	http.useHTTP10(true);   // no chunked encoding, so the JSON can be parsed straight from the stream
	http.setTimeout(8000);
	http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
	http.setUserAgent("vfd-clock/" FW_VERSION);
	const bool begun = https ? http.begin(secure, t.url) : http.begin(plain, t.url);
	if (!begun) return -1;

	const int code = http.GET();
	int result = code;
	if (code == HTTP_CODE_OK) {
		result = ERR_NO_VALUE;
		if (t.path[0] == 0) {
			String body = http.getString();
			body.trim();
			char* end = nullptr;
			value = strtod(body.c_str(), &end);
			if (end != body.c_str()) result = 0;
		} else {
			JsonDocument filter;
			walkPath(filter.to<JsonVariant>(), t.path, true).set(true);
			JsonDocument doc;
			const DeserializationError e =
				deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
			if (!e && toNumber(walkPath(doc.as<JsonVariant>(), t.path, false), value)) result = 0;
		}
	}
	http.end();
	return result;
}

static void task(void*) {
	for (;;) {
		vTaskDelay(pdMS_TO_TICKS(1000));
		if (WiFi.status() != WL_CONNECTED) continue;

		if (refreshAll) {
			refreshAll = false;
			memset(nextFetchMs, 0, sizeof(nextFetchMs));
		}

		for (int i = 0; i < MAX_TICKERS; i++) {
			Settings::lock();
			const bool used = i < Settings::cfg.nTickers && Settings::cfg.tickers[i].url[0] != 0;
			const Ticker t = Settings::cfg.tickers[i];
			Settings::unlock();
			if (!used) continue;
			if (nextFetchMs[i] != 0 && (int32_t)(millis() - nextFetchMs[i]) < 0) continue;

			double value = 0;
			const int err = fetch(t, value);
			log_i("ticker %d '%s': err=%d value=%f", i, t.name, err, value);

			portENTER_CRITICAL(&stateMux);
			states[i].err = err;
			if (err == 0) {
				states[i].value = value;
				states[i].valid = true;
				states[i].updatedMs = millis();
			}
			portEXIT_CRITICAL(&stateMux);

			nextFetchMs[i] = millis() + (err == 0 ? (uint32_t)t.every * 60000UL : RETRY_MS);
			if (nextFetchMs[i] == 0) nextFetchMs[i] = 1;   // 0 means "now"
			if (refreshAll) break;
		}
	}
}

void applyWifi() {
	WiFi.disconnect();
	if (Settings::cfg.ssid[0] == 0) return;
	WiFi.begin(Settings::cfg.ssid, Settings::cfg.pass);
	Timekeeper::startNtp(Settings::cfg.ntp);
}

void refreshTickers() {
	portENTER_CRITICAL(&stateMux);
	for (TickerState& s : states) s = TickerState();
	portEXIT_CRITICAL(&stateMux);
	refreshAll = true;
}

void begin() {
	WiFi.persistent(false);   // the credentials live in our own settings
	WiFi.mode(WIFI_STA);
	WiFi.setAutoReconnect(true);
	WiFi.setHostname("vfd-clock");
	applyWifi();
	// The TLS handshake runs on this task's stack
	xTaskCreatePinnedToCore(task, "tickers", 12288, nullptr, 1, nullptr, ARDUINO_RUNNING_CORE);
}

}  // namespace Net
