/********************************************************************************
  * @file     STM32 Software I2C driver
  * @author   A. Nerovny
  * @brief    This library realises the basic software i2c protocol
  *******************************************************************************/

#include "delay.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_gpio.h"
#include "stm32_sw_i2c.h"

static inline void i2c_delay_nop(soft_i2c_t *h) {
    for (volatile uint32_t i = 0; i < h->delay; i++) { __NOP(); }
}

static inline void i2c_delay_us(soft_i2c_t *h) {
    Delay_us(h->delay);
}

static inline void scl_h(soft_i2c_t *h) { HAL_GPIO_WritePin(h->scl_port, h->scl_pin, GPIO_PIN_SET);   }
static inline void scl_l(soft_i2c_t *h) { HAL_GPIO_WritePin(h->scl_port, h->scl_pin, GPIO_PIN_RESET); }
static inline void sda_h(soft_i2c_t *h) { HAL_GPIO_WritePin(h->sda_port, h->sda_pin, GPIO_PIN_SET);   }
static inline void sda_l(soft_i2c_t *h) { HAL_GPIO_WritePin(h->sda_port, h->sda_pin, GPIO_PIN_RESET); }
static inline uint8_t sda_r(soft_i2c_t *h) { return HAL_GPIO_ReadPin(h->sda_port, h->sda_pin) == GPIO_PIN_SET; }

/* START: SDA падает при высоком SCL */
static void i2c_start(soft_i2c_t *h) {
    sda_h(h); scl_h(h); i2c_delay_us(h);
    sda_l(h); i2c_delay_us(h);
    scl_l(h); i2c_delay_us(h);
}

/* STOP: SDA растёт при высоком SCL */
static void i2c_stop(soft_i2c_t *h) {
    scl_l(h); sda_l(h); i2c_delay_us(h);
    scl_h(h); i2c_delay_us(h);
    sda_h(h); i2c_delay_us(h);
}

/* Запись байта, возвращает 0 при ACK, -1 при NACK */
static int i2c_write_byte(soft_i2c_t *h, uint8_t b) {
    for (int i = 0; i < 8; i++) {
        if (b & 0x80) sda_h(h); else sda_l(h);
        i2c_delay_us(h);
        scl_h(h); i2c_delay_us(h);
        scl_l(h); i2c_delay_us(h);
        b <<= 1;
    }
    sda_h(h);                     /* отпускаем SDA для ACK */
    i2c_delay_us(h);
    scl_h(h); i2c_delay_us(h);
    int ack = sda_r(h) ? -1 : 0;  /* ACK = низкий уровень */
    scl_l(h); i2c_delay_us(h);
    return ack;
}

/* Чтение байта, ack=1 -> мастер выдаёт ACK, ack=0 -> NACK */
static uint8_t i2c_read_byte(soft_i2c_t *h, int ack) {
    uint8_t b = 0;
    sda_h(h);                     /* отпускаем линию */
    for (int i = 0; i < 8; i++) {
        i2c_delay_us(h);
        scl_h(h); i2c_delay_us(h);
        b = (uint8_t)((b << 1) | (sda_r(h) ? 1 : 0));
        scl_l(h); i2c_delay_us(h);
    }
    if (ack) sda_l(h); else sda_h(h);
    i2c_delay_us(h);
    scl_h(h); i2c_delay_us(h);
    scl_l(h); i2c_delay_us(h);
    sda_h(h);
    return b;
}

/**
 * Чтение регистров по I2C (транзакция "write register, repeated START, read N").
 *
 * @param handle   указатель на soft_i2c_t
 * @param address  7-битный адрес устройства
 * @param reg      адрес регистра внутри устройства
 * @param buffer   приёмный буфер
 * @param length   сколько байт прочитать
 * @return 0 при успехе, отрицательный код при ошибке
 */
int32_t i2c_read(void *handle, uint8_t address, uint8_t reg,
                 uint8_t *buffer, uint16_t length)
{
    if (handle == NULL || buffer == NULL || length == 0) {
        return I2C_ERR_PARAM;
    }
    soft_i2c_t *h = (soft_i2c_t *)handle;

    /* Фаза 1: адрес записи + регистр */
    i2c_start(h);
    if (i2c_write_byte(h, (uint8_t)(address << 1)) != 0) {      /* W */
        i2c_stop(h);
        return I2C_ERR_NACK;
    }
    if (i2c_write_byte(h, reg) != 0) {
        i2c_stop(h);
        return I2C_ERR_NACK;
    }

    /* Фаза 2: повторный START, адрес чтения */
    i2c_start(h);
    if (i2c_write_byte(h, (uint8_t)((address << 1) | 0x01)) != 0) { /* R */
        i2c_stop(h);
        return I2C_ERR_NACK;
    }

    /* Фаза 3: приём, ACK для всех кроме последнего байта */
    for (uint16_t i = 0; i < length; i++) {
        int ack = (i < (uint16_t)(length - 1)) ? 1 : 0;
        buffer[i] = i2c_read_byte(h, ack);
    }

    i2c_stop(h);
    return I2C_OK;
}

/**
 * Запись данных в регистр I2C-устройства (транзакция "write register + data").
 *
 * @param handle   указатель на soft_i2c_t
 * @param address  7-битный адрес устройства
 * @param reg      адрес регистра внутри устройства
 * @param buffer   передаваемые данные
 * @param size     количество байт для передачи
 * @return 0 при успехе, отрицательный код при ошибке
 */
int32_t i2c_write(void *handle, uint8_t address, uint8_t reg,
                  const uint8_t *buffer, uint16_t size)
{
    if (handle == NULL || (buffer == NULL && size != 0)) {
        return I2C_ERR_PARAM;
    }
    soft_i2c_t *h = (soft_i2c_t *)handle;

    i2c_start(h);

    /* Адрес устройства + бит записи */
    if (i2c_write_byte(h, (uint8_t)(address << 1)) != 0) {
        i2c_stop(h);
        return I2C_ERR_NACK;
    }

    /* Адрес регистра */
    if (i2c_write_byte(h, reg) != 0) {
        i2c_stop(h);
        return I2C_ERR_NACK;
    }

    /* Данные */
    for (uint16_t i = 0; i < size; i++) {
        if (i2c_write_byte(h, buffer[i]) != 0) {
            i2c_stop(h);
            return I2C_ERR_NACK;
        }
    }

    i2c_stop(h);
    return I2C_OK;
}
