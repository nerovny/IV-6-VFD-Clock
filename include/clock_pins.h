/*
*   @file   clock_pins.h
*   @brief  Pins definitions and inits header file
*/

#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_gpio.h"

// VFD board pins
#define DIGIT_BCD_PORT			GPIOA
#define	DIGIT_BCD_PIN_A			GPIO_PIN_0 //A0
#define	DIGIT_BCD_PIN_B			GPIO_PIN_1 //A1
#define	DIGIT_BCD_PIN_C			GPIO_PIN_2 //A2
#define	DIGIT_BCD_PIN_D			GPIO_PIN_3 //A3
#define	DIGIT_BCD_PIN_CLK		GPIO_PIN_7 //A7
#define	DIGIT_BCD_PIN_COLON		GPIO_PIN_5 //A5
#define DIGIT_BCD_PIN_RESET		GPIO_PIN_6 //A6
#define DIGIT_PWM_PORT			GPIOB
#define DIGIT_PWM_PIN			GPIO_PIN_9 // TIM4 CH4


// PCF8563 RTC pins
#define RTC_PORT                GPIOB
#define RTC_PIN_RESET           GPIO_PIN_0
#define RTC_PIN_DATA            GPIO_PIN_1
#define RTC_PIN_CLK             GPIO_PIN_10

// Software I2C pins definitions
#define SW_I2C_SDA_GPIO_Port    RTC_PORT
#define SW_I2C_SDA_Pin          RTC_PIN_DATA
#define SW_I2C_SCL_GPIO_Port    RTC_PORT
#define SW_I2C_SCL_Pin          RTC_PIN_CLK

// Rotary encoder pins on the TIM1
#define ENCODER_PORT            GPIOB       // TODO: GPIOA
#define ENCODER_PIN_BTN         GPIO_PIN_11 // GPIO_PIN_10
#define ENCODER_PIN_ENA         GPIO_PIN_12 // GPIO_PIN_8
#define ENCODER_PIN_ENB         GPIO_PIN_13 // GPIO_PIN_9
 
// Buzzer pin on the TIM4 CH3
#define BUZZER_PORT             GPIOA       // TODO: GPIOB
#define BUZZER_PIN              GPIO_PIN_8  // GPIO_PIN_8

// Mode button pin
#define MODE_PORT               GPIOB
#define MODE_PIN                GPIO_PIN_15

void DigitPins_Init(void);
void RTCPins_Init(void);