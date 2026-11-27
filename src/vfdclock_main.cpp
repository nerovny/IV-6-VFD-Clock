/********************************************************************************
  * @file     VFD Clock
  * @author   A. Nerovny
  * @brief    The main
  *******************************************************************************/

#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_gpio.h"
#include "stm32f1xx_hal_rcc.h"
#include "stm32f1xx_hal_rtc.h"
#include "stm32f1xx_hal_rtc_ex.h"
#include "stm32f1xx_hal_tim.h"
#include "clock_pins.h"
#include "clock_bcd.h" 
#include "delay.h"
#include "buzzer.h"
#include "encoder.h"
#include "pcf8563.h"
#include "stm32_sw_i2c.h"

// Time and date storage variables
struct tm rtc_stored;
struct tm rtc_current;
pcf8563_t pcf;


//
// The main device states
//
typedef enum {
	CLOCK_STATE_NORMAL, //Default
	CLOCK_STATE_ENCODER_TEST,
	CLOCK_STATE_SET_HOUR,
	CLOCK_STATE_SET_MINUTE,
	CLOCK_STATE_SET_SECOND 
} Clock_State_t;

Clock_State_t STATE = CLOCK_STATE_NORMAL;


//
// Encoder
//
typedef enum {
	BUTTON_IDLE,
	BUTTON_PRESSED
} Button_State_t;

Button_State_t BUTTON_STATE = BUTTON_IDLE;

Encoder_t Encoder = {
	RE_Count : 0,
	Rotation : Encoder_Rotate_Nothing, 
	Mode : Encoder_Mode_Normal,
	GPIO_A : ENCODER_PORT,
	GPIO_B : ENCODER_PORT,
	GPIO_BTN : ENCODER_PORT,
	GPIO_PIN_A : ENCODER_PIN_ENA,
	GPIO_PIN_B : ENCODER_PIN_ENB,
	GPIO_PIN_BTN : ENCODER_PIN_BTN
	};


uint8_t ClockTestCounter = 0;
uint8_t ClockSetHour = 0;
uint8_t ClockSetMinute = 0;
uint8_t ClockSetSecond = 0;


// Software i2c handler
// 5us delay = I2C Standard mode 100kbps
soft_i2c_t i2c1 = {
    .scl_port = SW_I2C_SCL_GPIO_Port, .scl_pin = SW_I2C_SCL_Pin,
    .sda_port = SW_I2C_SCL_GPIO_Port, .sda_pin = SW_I2C_SDA_Pin,
    .delay    = 5, 
	};


void SystemClock_Config(void);
void _Error_Handler(const char* file, int line);


int main(void) {
	HAL_Init();
	SystemClock_Config();
	DigitPins_Init();
	BuzzerInit();
	DelayUS_Init();
	HAL_Delay(10);
	Encoder_Init(&Encoder);
	RTCPins_Init();

	//Add pointers to the SW I2C functions
	pcf.read = &i2c_read;
	pcf.write = &i2c_write;
	pcf.handle = &i2c1;

	pcf8563_init(&pcf);

	//BuzzerStartDuration(400, 10, 100);
	DigitLEDSet(true);
	DigitBCDStartupRoll();
	DigitLEDSet(false);
	DigitBCDReset();
	//BuzzerStartDuration(600, 10, 100);

	//force the initial button state
	BUTTON_STATE = BUTTON_IDLE;

	while (1) { // MAIN LOOP
		BuzzerUpdate();
		switch (STATE) {
			case CLOCK_STATE_NORMAL: {
				pcf8563_read(&pcf, &rtc_stored);
				DigitLEDSet(true);
				if (rtc_stored.tm_sec != rtc_current.tm_sec) {
					rtc_current = rtc_stored;
					DigitBCDPrint(rtc_current.tm_hour, rtc_current.tm_min, rtc_current.tm_sec);
				}
				if (BUTTON_STATE == BUTTON_PRESSED) {
					BUTTON_STATE = BUTTON_IDLE;
					STATE = CLOCK_STATE_SET_HOUR;
					rtc_current = rtc_stored;
					ClockSetHour = rtc_current.tm_hour;
					ClockSetMinute = rtc_current.tm_min;
					ClockSetSecond = rtc_current.tm_sec;
					break;
				}
				break;
			}
			case CLOCK_STATE_ENCODER_TEST: {
				Encoder_Rotation_t Rotation;
				Rotation = Encoder_Get(&Encoder);
				if (Rotation == Encoder_Rotate_Increment) {
					if (ClockTestCounter < 99) {
						ClockTestCounter += 1;
					}
				} else if (Rotation == Encoder_Rotate_Decrement) {
					if (ClockTestCounter > 0) {
						ClockTestCounter -= 1;
					} else (ClockTestCounter = 0);
				}
				DigitBCDPrint(100, 100, ClockTestCounter);
				break;
			}
			case CLOCK_STATE_SET_HOUR: {
				DigitLEDSet(false);
				Encoder_Rotation_t Rotation;
				Rotation = Encoder_Get(&Encoder);
				if (Rotation == Encoder_Rotate_Increment) {
					if (ClockSetHour < 23) {
						ClockSetHour += 1;
					}
				} else if (Rotation == Encoder_Rotate_Decrement) {
					if (ClockSetHour > 0) {
						ClockSetHour -= 1;
					} else (ClockSetHour = 0);
				}
				DigitBCDPrint(ClockSetHour, 100, 100);

				if (BUTTON_STATE == BUTTON_PRESSED) {
					BUTTON_STATE = BUTTON_IDLE;
					STATE = CLOCK_STATE_SET_MINUTE;
					break;
				}
				break;
			}
			case CLOCK_STATE_SET_MINUTE: {
				Encoder_Rotation_t Rotation;
				Rotation = Encoder_Get(&Encoder);
				if (Rotation == Encoder_Rotate_Increment) {
					if (ClockSetMinute < 59) {
						ClockSetMinute += 1;
					}
				} else if (Rotation == Encoder_Rotate_Decrement) {
					if (ClockSetMinute > 0) {
						ClockSetMinute -= 1;
					} else (ClockSetMinute = 0);
				}
				DigitBCDPrint(ClockSetHour, ClockSetMinute, 100);

				if (BUTTON_STATE == BUTTON_PRESSED) {
					BUTTON_STATE = BUTTON_IDLE;
					STATE = CLOCK_STATE_SET_SECOND;
					break;
				}
				break;
			}
			case CLOCK_STATE_SET_SECOND: {
				Encoder_Rotation_t Rotation;
				Rotation = Encoder_Get(&Encoder);
				if (Rotation == Encoder_Rotate_Increment) {
					if (ClockSetSecond < 59) {
						ClockSetSecond += 1;
					}
				} else if (Rotation == Encoder_Rotate_Decrement) {
					if (ClockSetSecond > 0) {
						ClockSetSecond -= 1;
					} else (ClockSetSecond = 0);
				}
				DigitBCDPrint(ClockSetHour, ClockSetMinute, ClockSetSecond);

				if (BUTTON_STATE == BUTTON_PRESSED) {
					BUTTON_STATE = BUTTON_IDLE;
					STATE = CLOCK_STATE_NORMAL;
					rtc_current.tm_sec = ClockSetSecond;
					rtc_current.tm_min = ClockSetMinute;
					rtc_current.tm_hour = ClockSetHour;
					pcf8563_write(&pcf, &rtc_current);
					break;
				}
				break;
			}
			default:
				break;
		}
	} // MAIN LOOP END
	return 0;
}

void SystemClock_Config(void) {

	__HAL_RCC_PWR_CLK_ENABLE();

	RCC_OscInitTypeDef RCC_OscInitStruct;
	RCC_ClkInitTypeDef RCC_ClkInitStruct;
	RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_LSE;
	RCC_OscInitStruct.HSEState = RCC_HSE_ON;
	RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
	RCC_OscInitStruct.LSIState = RCC_LSE_ON;
	RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
	RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
	RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;

	if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
		_Error_Handler(__FILE__, __LINE__);
  	}

	RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
				|RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
	RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
	RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
	RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
	RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

	if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, 
				FLASH_LATENCY_2) != HAL_OK) {
		_Error_Handler(__FILE__, __LINE__);
	}

	//Configure the SysTick frequency, clock source and interrupt priority.
	// HAL_Delay(1) is 1ms
	HAL_SYSTICK_Config(HAL_RCC_GetHCLKFreq()/1000);
	HAL_SYSTICK_CLKSourceConfig(SYSTICK_CLKSOURCE_HCLK);
	HAL_NVIC_SetPriority(SysTick_IRQn, 0, 0);
}

void _Error_Handler(const char* file, int line) {
	//Error occured so we did nothing
}

extern "C" void EXTI15_10_IRQHandler(void) {
  	HAL_GPIO_EXTI_IRQHandler(ENCODER_PIN_ENA);
	HAL_GPIO_EXTI_IRQHandler(ENCODER_PIN_BTN);
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
	__HAL_GPIO_EXTI_CLEAR_IT(ENCODER_PIN_ENA);
	__HAL_GPIO_EXTI_CLEAR_IT(ENCODER_PIN_BTN);
  	if (GPIO_Pin == ENCODER_PIN_ENA) {
    	Encoder_Process(&Encoder);
  	}
	if (GPIO_Pin == ENCODER_PIN_BTN) {
		BUTTON_STATE = BUTTON_PRESSED;
	}
}

extern "C" void SysTick_Handler(void) {
	HAL_IncTick();
	HAL_SYSTICK_IRQHandler();
}