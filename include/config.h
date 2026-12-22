// Pin map and build-time options for the ESP32 port.
// Default pins are for a 30/38-pin ESP32-WROOM-32 DevKit. Change them here to match your wiring.
#pragma once
#include <Arduino.h>

#define FW_VERSION "2.0.0"

// ---- VFD board (CD4511 latches selected by a CD4017 counter) ----
#define PIN_BCD_A       16
#define PIN_BCD_B       17
#define PIN_BCD_C       18
#define PIN_BCD_D       19
#define PIN_BCD_CLK     23   // CD4017 clock
#define PIN_BCD_RESET   25   // CD4017 reset
#define PIN_COLON       26   // colon LEDs
#define PIN_DIM_PWM     27   // CD4511 BI (blanking) input, used for brightness

// ---- PCF8563 RTC (hardware I2C) ----
#define PIN_RTC_SDA     21
#define PIN_RTC_SCL     22

// ---- Rotary encoder and MODE button (the board has external pull-ups) ----
#define PIN_ENC_A       32
#define PIN_ENC_B       33
#define PIN_ENC_BTN     34   // input-only pin, needs the external pull-up
#define PIN_MODE_BTN    35   // input-only pin, needs the external pull-up

// ---- Buzzer ----
#define PIN_BUZZER      4

// ---- LEDC ----
#define LEDC_CH_DIM     0
#define LEDC_CH_BUZZER  2    // must use a different timer than LEDC_CH_DIM
#define DIM_PWM_FREQ    500

// ---- BLE ----
#define BLE_DEVICE_NAME "VFD-Clock"
// 1: pairing with a 6-digit passkey shown on the tubes (recommended, the link carries the WiFi password)
// 0: open link, no pairing
#define BLE_USE_PASSKEY 1

// ---- Limits ----
#define MAX_ALARMS      8
#define MAX_TICKERS     6
#define MAX_TIMERS      3
