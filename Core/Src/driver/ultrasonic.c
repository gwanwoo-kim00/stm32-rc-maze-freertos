#include "ultrasonic.h"
#include "main.h"

#define ULTRASONIC_TIMEOUT_US 30000U
#define TRIGGER_PULSE_US      10U

typedef struct
{
    GPIO_TypeDef *trig_port;
    uint16_t trig_pin;

    GPIO_TypeDef *echo_port;
    uint16_t echo_pin;
} ultrasonic_pin_t;

static const ultrasonic_pin_t sensor_pins[ULTRASONIC_COUNT] =
{
    {GPIOB, GPIO_PIN_10, GPIOB, GPIO_PIN_4},
    {GPIOA, GPIO_PIN_9,  GPIOA, GPIO_PIN_8},
    {GPIOB, GPIO_PIN_5,  GPIOB, GPIO_PIN_3}
};

static uint32_t cycles_per_us = 0;

static void ultrasonic_delay_us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t wait_cycles = us * cycles_per_us;

    while ((uint32_t)(DWT->CYCCNT - start)
           < wait_cycles)
    {
    }
}

void ultrasonic_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    cycles_per_us = HAL_RCC_GetHCLKFreq() / 1000000U;

    for (uint8_t i = 0; i < ULTRASONIC_COUNT; i++)
    {
        HAL_GPIO_WritePin(
            sensor_pins[i].trig_port,
            sensor_pins[i].trig_pin,
            GPIO_PIN_RESET
        );
    }
}

uint8_t ultrasonic_read_cm(
    ultrasonic_id_t sensor,
    uint16_t *distance_cm)
{
    if ((unsigned)sensor >= ULTRASONIC_COUNT ||
        distance_cm == 0 ||
        cycles_per_us == 0)
    {
        return 0;
    }

    const ultrasonic_pin_t *pin =
        &sensor_pins[sensor];

    if (HAL_GPIO_ReadPin(
            pin->echo_port,
            pin->echo_pin) != GPIO_PIN_RESET)
    {
        return 0;
    }

    HAL_GPIO_WritePin(
        pin->trig_port,
        pin->trig_pin,
        GPIO_PIN_RESET
    );

    ultrasonic_delay_us(2);

    HAL_GPIO_WritePin(
        pin->trig_port,
        pin->trig_pin,
        GPIO_PIN_SET
    );

    ultrasonic_delay_us(TRIGGER_PULSE_US);

    HAL_GPIO_WritePin(
        pin->trig_port,
        pin->trig_pin,
        GPIO_PIN_RESET
    );

    uint32_t start = DWT->CYCCNT;
    uint32_t timeout =
        ULTRASONIC_TIMEOUT_US * cycles_per_us;

    while (HAL_GPIO_ReadPin(
        pin->echo_port,
        pin->echo_pin) == GPIO_PIN_RESET)
    {
        if ((uint32_t)(DWT->CYCCNT - start)
            >= timeout)
        {
            return 0;
        }
    }

    uint32_t echo_start = DWT->CYCCNT;

    while (HAL_GPIO_ReadPin(
        pin->echo_port,
        pin->echo_pin) == GPIO_PIN_SET)
    {
        if ((uint32_t)(DWT->CYCCNT - echo_start)
            >= timeout)
        {
            return 0;
        }
    }

    uint32_t echo_cycles =
        (uint32_t)(DWT->CYCCNT - echo_start);

    uint32_t echo_us = echo_cycles / cycles_per_us;

    uint32_t cm = (echo_us + 29U) / 58U;

    if (cm < 2U || cm > 400U)
    {
        return 0;
    }

    *distance_cm = (uint16_t)cm;

    return 1;
}
