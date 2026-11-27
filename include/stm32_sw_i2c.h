/********************************************************************************
  * @file     STM32 Software I2C driver
  * @author   A. Nerovny
  * @brief    This library realises the basic software i2c protocol
  *******************************************************************************/

#include "stm32f1xx_hal.h"
#include <stdint.h>
#include <stddef.h>

/* Дескриптор программной шины I2C */
typedef struct {
    GPIO_TypeDef *scl_port;
    uint16_t      scl_pin;
    GPIO_TypeDef *sda_port;
    uint16_t      sda_pin;
    uint32_t      delay;      /* подбор под частоту (грубая задержка) */
} soft_i2c_t;

/* Коды возврата */
#define I2C_OK           0
#define I2C_ERR_PARAM   -1
#define I2C_ERR_NACK    -2
#define I2C_ERR_TIMEOUT -3

int32_t i2c_read(void *handle, uint8_t address, uint8_t reg, uint8_t *buffer, uint16_t length);
int32_t i2c_write(void *handle, uint8_t address, uint8_t reg, const uint8_t *buffer, uint16_t size);
