#include "settings.h"
#include <Preferences.h>

namespace Settings {

Config cfg;

static SemaphoreHandle_t mutex = nullptr;
static const char* NVS_NAMESPACE = "vfdclock";
static const char* NVS_KEY = "cfg";

void lock() { xSemaphoreTake(mutex, portMAX_DELAY); }
void unlock() { xSemaphoreGive(mutex); }

static void copyStr(char* dst, size_t size, const char* src) {
	strlcpy(dst, src ? src : "", size);
}

template <typename T>
static void readNum(JsonObjectConst o, const char* key, T& dst, long lo, long hi) {
	JsonVariantConst v = o[key];
	if (v.isNull()) return;
	dst = (T)constrain(v.as<long>(), lo, hi);
}

static void readBool(JsonObjectConst o, const char* key, bool& dst) {
	JsonVariantConst v = o[key];
	if (!v.isNull()) dst = v.as<bool>();
}

void toJson(JsonObject out, bool withSecrets) {
	out["bright"] = cfg.bright;
	out["nightEn"] = cfg.nightEn;
	out["nightBright"] = cfg.nightBright;
	out["nightFrom"] = cfg.nightFrom;
	out["nightTo"] = cfg.nightTo;
	out["tz"] = cfg.tz;
	out["colonBlink"] = cfg.colonBlink;
	out["chime"] = cfg.chime;
	out["showDate"] = cfg.showDate;
	out["infoEvery"] = cfg.infoEvery;
	out["infoFor"] = cfg.infoFor;
	out["ssid"] = cfg.ssid;
	if (withSecrets) out["pass"] = cfg.pass;
	else out["passSet"] = cfg.pass[0] != 0;
	out["ntp"] = cfg.ntp;

	JsonArray alarms = out["alarms"].to<JsonArray>();
	for (int i = 0; i < cfg.nAlarms; i++) {
		JsonObject a = alarms.add<JsonObject>();
		a["en"] = cfg.alarms[i].en;
		a["h"] = cfg.alarms[i].h;
		a["m"] = cfg.alarms[i].m;
		a["days"] = cfg.alarms[i].days;
	}

	JsonArray tickers = out["tickers"].to<JsonArray>();
	for (int i = 0; i < cfg.nTickers; i++) {
		JsonObject t = tickers.add<JsonObject>();
		t["name"] = cfg.tickers[i].name;
		t["url"] = cfg.tickers[i].url;
		t["path"] = cfg.tickers[i].path;
		t["dec"] = cfg.tickers[i].dec;
		t["every"] = cfg.tickers[i].every;
	}
}

void fromJson(JsonObjectConst in) {
	lock();
	readNum(in, "bright", cfg.bright, 0, 255);
	readBool(in, "nightEn", cfg.nightEn);
	readNum(in, "nightBright", cfg.nightBright, 0, 255);
	readNum(in, "nightFrom", cfg.nightFrom, 0, 1439);
	readNum(in, "nightTo", cfg.nightTo, 0, 1439);
	readNum(in, "tz", cfg.tz, -720, 840);
	readBool(in, "colonBlink", cfg.colonBlink);
	readBool(in, "chime", cfg.chime);
	readBool(in, "showDate", cfg.showDate);
	readNum(in, "infoEvery", cfg.infoEvery, 0, 3600);
	readNum(in, "infoFor", cfg.infoFor, 1, 60);
	if (!in["ssid"].isNull()) copyStr(cfg.ssid, sizeof(cfg.ssid), in["ssid"]);
	if (!in["pass"].isNull()) copyStr(cfg.pass, sizeof(cfg.pass), in["pass"]);
	if (!in["ntp"].isNull()) copyStr(cfg.ntp, sizeof(cfg.ntp), in["ntp"]);

	// The lists are replaced as a whole
	if (in["alarms"].is<JsonArrayConst>()) {
		cfg.nAlarms = 0;
		for (JsonObjectConst a : in["alarms"].as<JsonArrayConst>()) {
			if (cfg.nAlarms >= MAX_ALARMS) break;
			Alarm& dst = cfg.alarms[cfg.nAlarms++];
			dst = Alarm();
			readBool(a, "en", dst.en);
			readNum(a, "h", dst.h, 0, 23);
			readNum(a, "m", dst.m, 0, 59);
			readNum(a, "days", dst.days, 0, 0x7F);
		}
	}
	if (in["tickers"].is<JsonArrayConst>()) {
		cfg.nTickers = 0;
		for (JsonObjectConst t : in["tickers"].as<JsonArrayConst>()) {
			if (cfg.nTickers >= MAX_TICKERS) break;
			Ticker& dst = cfg.tickers[cfg.nTickers++];
			dst = Ticker();
			copyStr(dst.name, sizeof(dst.name), t["name"]);
			copyStr(dst.url, sizeof(dst.url), t["url"]);
			copyStr(dst.path, sizeof(dst.path), t["path"]);
			readNum(t, "dec", dst.dec, -1, 4);
			readNum(t, "every", dst.every, 1, 1440);
		}
	}
	unlock();
}

void begin() {
	mutex = xSemaphoreCreateMutex();
	Preferences prefs;
	if (!prefs.begin(NVS_NAMESPACE, true)) return;   // nothing saved yet
	const String json = prefs.getString(NVS_KEY, "");
	prefs.end();
	if (json.isEmpty()) return;

	JsonDocument doc;
	if (deserializeJson(doc, json) == DeserializationError::Ok) {
		fromJson(doc.as<JsonObjectConst>());
	}
}

void save() {
	JsonDocument doc;
	toJson(doc.to<JsonObject>(), true);
	String json;
	serializeJson(doc, json);

	Preferences prefs;
	prefs.begin(NVS_NAMESPACE, false);
	prefs.putString(NVS_KEY, json);
	prefs.end();
}

}  // namespace Settings
