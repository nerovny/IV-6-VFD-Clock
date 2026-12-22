#include "buzzer.h"
#include "config.h"

namespace Buzzer {

enum Mode { IDLE, BEEP, ALARM };

static Mode mode = IDLE;
static uint32_t startMs = 0;
static uint32_t beepMs = 0;
static bool toneOn = false;

static const uint32_t ALARM_FREQ = 2000;

static void tone(uint32_t freq) {
	if (freq) {
		ledcWriteTone(LEDC_CH_BUZZER, freq);
		toneOn = true;
	} else {
		ledcWrite(LEDC_CH_BUZZER, 0);
		toneOn = false;
	}
}

void begin() {
	ledcSetup(LEDC_CH_BUZZER, ALARM_FREQ, 8);
	ledcAttachPin(PIN_BUZZER, LEDC_CH_BUZZER);
	ledcWrite(LEDC_CH_BUZZER, 0);
}

void beep(uint32_t frequency, uint32_t durationMs) {
	if (mode == ALARM) return;
	mode = BEEP;
	startMs = millis();
	beepMs = durationMs;
	tone(frequency);
}

void startAlarm() {
	if (mode == ALARM) return;
	mode = ALARM;
	startMs = millis();
	toneOn = false;
}

void stop() {
	mode = IDLE;
	tone(0);
}

void update() {
	const uint32_t t = millis() - startMs;
	if (mode == BEEP) {
		if (t >= beepMs) stop();
	} else if (mode == ALARM) {
		// four 80 ms beeps, then silence up to 1.2 s
		const uint32_t phase = t % 1200;
		const bool on = phase < 640 && (phase / 80) % 2 == 0;
		if (on != toneOn) tone(on ? ALARM_FREQ : 0);
	}
}

}  // namespace Buzzer
