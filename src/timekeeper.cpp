#include "timekeeper.h"
#include <Wire.h>
#include <sys/time.h>
#include <esp_sntp.h>
#include "config.h"
#include "pcf8563.h"

namespace Timekeeper {

// The TZ variable is never set, so the C library works in UTC and mktime() == timegm().
// The local offset is applied by hand in localTime().

static const time_t MIN_VALID_EPOCH = 1704067200;   // 2024-01-01

static pcf8563_t pcf;
static bool rtcPresent = false;
static volatile bool ntpSynced = false;

static int32_t i2cRead(void*, uint8_t address, uint8_t reg, uint8_t* buffer, uint16_t size) {
	Wire.beginTransmission(address);
	Wire.write(reg);
	if (Wire.endTransmission(false) != 0) return -2;
	if (Wire.requestFrom(address, (uint8_t)size) != size) return -2;
	for (uint16_t i = 0; i < size; i++) buffer[i] = Wire.read();
	return 0;
}

static int32_t i2cWrite(void*, uint8_t address, uint8_t reg, const uint8_t* buffer, uint16_t size) {
	Wire.beginTransmission(address);
	Wire.write(reg);
	Wire.write(buffer, size);
	return Wire.endTransmission() == 0 ? 0 : -2;
}

static void setSystemTime(time_t epoch) {
	const struct timeval tv = {epoch, 0};
	settimeofday(&tv, nullptr);
}

static void writeRtc(time_t epoch) {
	if (!rtcPresent) return;
	struct tm t;
	gmtime_r(&epoch, &t);
	pcf8563_write(&pcf, &t);
}

static void onNtpSync(struct timeval*) {
	ntpSynced = true;   // called from the SNTP task, the RTC is written in update()
}

void begin() {
	Wire.begin(PIN_RTC_SDA, PIN_RTC_SCL, 100000);
	pcf.read = &i2cRead;
	pcf.write = &i2cWrite;
	pcf.handle = nullptr;
	rtcPresent = pcf8563_init(&pcf) == PCF8563_OK;
	if (!rtcPresent) {
		log_e("PCF8563 not found");
		return;
	}

	struct tm t = {};
	// PCF8563_ERR_LOW_VOLTAGE means the backup battery was lost and the time is garbage
	if (pcf8563_read(&pcf, &t) == PCF8563_OK) {
		t.tm_isdst = 0;
		const time_t epoch = mktime(&t);
		if (epoch >= MIN_VALID_EPOCH) setSystemTime(epoch);
	}
}

void startNtp(const char* server) {
	static char serverName[48];   // SNTP keeps the pointer
	strlcpy(serverName, server, sizeof(serverName));
	sntp_set_time_sync_notification_cb(onNtpSync);
	configTime(0, 0, serverName);
}

void update() {
	if (ntpSynced) {
		ntpSynced = false;
		writeRtc(nowUtc());
	}
}

bool valid() {
	return nowUtc() >= MIN_VALID_EPOCH;
}

time_t nowUtc() {
	return time(nullptr);
}

void setUtc(time_t epoch) {
	setSystemTime(epoch);
	writeRtc(epoch);
}

void localTime(int tzMinutes, struct tm* out) {
	const time_t shifted = nowUtc() + (time_t)tzMinutes * 60;
	gmtime_r(&shifted, out);
}

time_t localToUtc(const struct tm* local, int tzMinutes) {
	struct tm t = *local;
	t.tm_isdst = 0;
	return mktime(&t) - (time_t)tzMinutes * 60;
}

}  // namespace Timekeeper
