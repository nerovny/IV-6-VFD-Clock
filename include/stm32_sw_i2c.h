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

static inline void i2c_delay(soft_i2c_t *h);
static inline void scl_h(soft_i2c_t *h);
static inline void scl_l(soft_i2c_t *h);
static inline void sda_h(soft_i2c_t *h);
static inline void sda_l(soft_i2c_t *h);
static inline uint8_t sda_r(soft_i2c_t *h);

static void i2c_start(soft_i2c_t *h);
static void i2c_stop(soft_i2c_t *h);
static int i2c_write_byte(soft_i2c_t *h, uint8_t b);
static uint8_t i2c_read_byte(soft_i2c_t *h, int ack);

int32_t i2c_read(void *handle, uint8_t address, uint8_t reg, uint8_t *buffer, uint16_t length);
int32_t i2c_write(void *handle, uint8_t address, uint8_t reg, const uint8_t *buffer, uint16_t size);
