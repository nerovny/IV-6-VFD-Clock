/*
*   @file   clock_bcd.h
*   @brief  BCD handling definitions and functions header file
*/

#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_gpio.h"
#include "clock_pins.h"
#include "clock_bcd.h"
#include "delay.h"
#include "buzzer.h"

unsigned int num_high_buf = 0;
unsigned int num_mid_buf = 0;
unsigned int num_low_buf = 0;

void DigitBCDReset(void) {
	GPIOA->BSRR = DIGIT_BCD_PIN_RESET;
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BRR = DIGIT_BCD_PIN_RESET;
	for (int i = 0; i <= 8; i++) {
		GPIOA->BSRR = DIGIT_BCD_PIN_CLK;
		Delay_us(DIGIT_DELAY_US);
		GPIOA->BRR = DIGIT_BCD_PIN_CLK;
		Delay_us(DIGIT_DELAY_US);
	}
}

void DigitBCDEOL(int current_pos) {
	for (int i = current_pos; i <= 9; i++) {
		GPIOA->BSRR = DIGIT_BCD_PIN_CLK;
		Delay_us(DIGIT_DELAY_US);
		GPIOA->BRR = DIGIT_BCD_PIN_CLK;
		Delay_us(DIGIT_DELAY_US);
	}
}

void DigitBCDPrint(unsigned int num_high, unsigned int num_middle, unsigned int num_low) {
	uint8_t high_byte;
	uint8_t mid_byte;
	uint8_t low_byte;

	if ((num_high != num_high_buf) || (num_middle != num_mid_buf) || (num_low != num_low_buf)){
		num_high_buf = num_high;
		num_mid_buf = num_middle;
		num_low_buf = num_low;
		if (num_high < 100){
			high_byte = INT_TO_BCD_8BIT(num_high);
		} else high_byte = 0xFF;
		
		if (num_middle < 100){
			mid_byte = INT_TO_BCD_8BIT(num_middle);
		} else mid_byte = 0xFF;
		
		if (num_low < 100){
			low_byte = INT_TO_BCD_8BIT(num_low);
		} else low_byte = 0xFF;

		DIGIT_PWM_PORT->BRR = DIGIT_PWM_PIN;
		Delay_us(DIGIT_DELAY_US*10);
		DIGIT_PWM_PORT->BSRR = DIGIT_PWM_PIN;

		/* LEFT-TO-RIGHT */
		DigitBCDPrintByte(high_byte);
		DigitBCDPrintByte(mid_byte);
		DigitBCDPrintByte(low_byte);

		DigitBCDEOL(6);
	}
}

void DigitBCDPrintByte(uint8_t bcd_byte) {
	GPIOA->BSRR = DIGIT_BCD_PIN_CLK;
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BRR = DIGIT_BYTE_CLEAN;
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BSRR = (bcd_byte >> 4) & 0x0F; //extract higher nibble
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BRR = DIGIT_BCD_PIN_CLK;
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BSRR = DIGIT_BCD_PIN_CLK;
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BRR = DIGIT_BYTE_CLEAN;
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BSRR = bcd_byte & 0x0F; //extract lower nibble by the 0x00001111 mask
	Delay_us(DIGIT_DELAY_US);
	GPIOA->BRR = DIGIT_BCD_PIN_CLK;
	Delay_us(DIGIT_DELAY_US);
}

void DigitBCDStartupRoll(void) {
	DigitBCDReset();
	GPIOA->BSRR = DIGIT_BCD_PIN_COLON;
	for (int i = 0; i <= 99; i++) {
		BuzzerUpdate();
		DigitBCDPrint(i, i, i);
		HAL_Delay(DIGIT_STARTUP_DELAY);
	}
}

void DigitLEDSet(bool led_state) {
	if (led_state) {
		HAL_GPIO_WritePin(DIGIT_BCD_PORT, DIGIT_BCD_PIN_COLON, GPIO_PIN_SET);
	} else {
		HAL_GPIO_WritePin(DIGIT_BCD_PORT, DIGIT_BCD_PIN_COLON, GPIO_PIN_RESET);
	}
}

void DigitLEDToggle(void) {
	HAL_GPIO_TogglePin(DIGIT_BCD_PORT, DIGIT_BCD_PIN_COLON);
}