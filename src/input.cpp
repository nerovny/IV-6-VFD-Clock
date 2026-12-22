#include "input.h"
#include "config.h"

namespace Input {

static const uint32_t DEBOUNCE_MS = 200;

static volatile int32_t encCount = 0;
static volatile bool encBtn = false;
static volatile bool modeBtn = false;
static volatile uint32_t encBtnMs = 0;
static volatile uint32_t modeBtnMs = 0;

static void IRAM_ATTR onEncoderA() {
	// Same decoding as in the STM32 firmware: sample B on the rising edge of A
	if (digitalRead(PIN_ENC_B)) encCount = encCount - 1;
	else encCount = encCount + 1;
}

static void IRAM_ATTR onEncoderButton() {
	const uint32_t now = millis();
	if (now - encBtnMs > DEBOUNCE_MS) {
		encBtnMs = now;
		encBtn = true;
	}
}

static void IRAM_ATTR onModeButton() {
	const uint32_t now = millis();
	if (now - modeBtnMs > DEBOUNCE_MS) {
		modeBtnMs = now;
		modeBtn = true;
	}
}

void begin() {
	pinMode(PIN_ENC_A, INPUT_PULLUP);
	pinMode(PIN_ENC_B, INPUT_PULLUP);
	pinMode(PIN_ENC_BTN, INPUT);    // GPIO34..39 have no internal pull-ups
	pinMode(PIN_MODE_BTN, INPUT);
	attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoderA, RISING);
	attachInterrupt(digitalPinToInterrupt(PIN_ENC_BTN), onEncoderButton, FALLING);
	attachInterrupt(digitalPinToInterrupt(PIN_MODE_BTN), onModeButton, FALLING);
}

int encoderDelta() {
	noInterrupts();
	const int d = encCount;
	encCount = 0;
	interrupts();
	return d;
}

bool encoderPressed() {
	if (!encBtn) return false;
	encBtn = false;
	return true;
}

bool modePressed() {
	if (!modeBtn) return false;
	modeBtn = false;
	return true;
}

}  // namespace Input
