#include "display.h"
#include "config.h"

namespace Display {

// Signal propagation delay for the 4000-series logic, us
static const uint32_t DELAY_US = 20;

static uint8_t shown[6] = {0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE};  // force the first update
static uint8_t brightness = 255;

static inline void clockPulse() {
	digitalWrite(PIN_BCD_CLK, HIGH);
	delayMicroseconds(DELAY_US);
	digitalWrite(PIN_BCD_CLK, LOW);
	delayMicroseconds(DELAY_US);
}

static inline void putNibble(uint8_t v) {
	digitalWrite(PIN_BCD_A, v & 1);
	digitalWrite(PIN_BCD_B, (v >> 1) & 1);
	digitalWrite(PIN_BCD_C, (v >> 2) & 1);
	digitalWrite(PIN_BCD_D, (v >> 3) & 1);
}

// Reset the CD4017 and park it on an unused output ("before the first digit"),
// so that every latch holds its value.
static void resetCounter() {
	digitalWrite(PIN_BCD_RESET, HIGH);
	delayMicroseconds(DELAY_US);
	digitalWrite(PIN_BCD_RESET, LOW);
	for (int i = 0; i <= 8; i++) clockPulse();
}

void begin() {
	const uint8_t outs[] = {PIN_BCD_A, PIN_BCD_B, PIN_BCD_C, PIN_BCD_D,
	                        PIN_BCD_CLK, PIN_BCD_RESET, PIN_COLON};
	for (uint8_t p : outs) {
		pinMode(p, OUTPUT);
		digitalWrite(p, LOW);
	}
	ledcSetup(LEDC_CH_DIM, DIM_PWM_FREQ, 8);
	ledcAttachPin(PIN_DIM_PWM, LEDC_CH_DIM);
	ledcWrite(LEDC_CH_DIM, brightness);
	resetCounter();
}

void setDigits(const uint8_t digits[6]) {
	if (memcmp(digits, shown, 6) == 0) return;
	memcpy(shown, digits, 6);

	// Each rising clock edge moves the CD4017 to the next latch (it becomes transparent)
	// and closes the previous one, which keeps the nibble that is still on the bus.
	for (int i = 0; i < 6; i++) {
		digitalWrite(PIN_BCD_CLK, HIGH);
		delayMicroseconds(DELAY_US);
		putNibble(digits[i] > 9 ? BLANK : digits[i]);
		delayMicroseconds(DELAY_US);
		digitalWrite(PIN_BCD_CLK, LOW);
		delayMicroseconds(DELAY_US);
	}
	// Step over the unused outputs back to the parking position
	for (int i = 6; i <= 9; i++) clockPulse();
}

void showPairs(unsigned high, unsigned mid, unsigned low) {
	const unsigned v[3] = {high, mid, low};
	uint8_t d[6];
	for (int i = 0; i < 3; i++) {
		if (v[i] < 100) {
			d[i * 2] = v[i] / 10;
			d[i * 2 + 1] = v[i] % 10;
		} else {
			d[i * 2] = d[i * 2 + 1] = BLANK;
		}
	}
	setDigits(d);
}

void showNumber(uint32_t value, uint8_t minDigits) {
	if (value > 999999) value = 999999;
	uint8_t d[6];
	for (int i = 5; i >= 0; i--) {
		const uint8_t pos = 5 - i;   // 0 = rightmost
		d[i] = (value > 0 || pos < minDigits) ? value % 10 : BLANK;
		value /= 10;
	}
	setDigits(d);
}

void blank() {
	const uint8_t d[6] = {BLANK, BLANK, BLANK, BLANK, BLANK, BLANK};
	setDigits(d);
}

void setColon(bool on) {
	digitalWrite(PIN_COLON, on ? HIGH : LOW);
}

void setBrightness(uint8_t level) {
	if (level == brightness) return;
	brightness = level;
	ledcWrite(LEDC_CH_DIM, level);
}

void startupRoll() {
	resetCounter();
	setColon(true);
	for (unsigned i = 0; i <= 99; i++) {
		showPairs(i, i, i);
		delay(20);
	}
	setColon(false);
}

}  // namespace Display
