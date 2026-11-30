#pragma once

#include <stdint.h>
#include "driver/gpio.h"
#include "driver/ledc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    gpio_num_t in1;          /* direction pin 1 */
    gpio_num_t in2;          /* direction pin 2 */
    ledc_channel_t channel;  /* LEDC channel driving the EN pin */
    int8_t speed;            /* current speed, -100..100 */
} motor_t;

/**
 * Initialize one L298N motor channel.
 *  - in1/in2: direction GPIOs (IN1/IN2 or IN3/IN4)
 *  - en_gpio: PWM GPIO (ENA/ENB), bound to an LEDC channel
 *  - channel: LEDC channel to use for the EN pin
 */
void motor_init(motor_t *m, gpio_num_t in1, gpio_num_t in2,
                gpio_num_t en_gpio, ledc_channel_t channel);

/**
 * Set motor speed and direction.
 *  speed: -100..100 (0 = coast/stop, sign = direction)
 */
void motor_set_speed(motor_t *m, int speed);

/* Hard stop: both direction pins low, duty 0. */
void motor_stop(motor_t *m);

#ifdef __cplusplus
}
#endif
