#include "motor.h"

#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "motor";

#define MOTOR_PWM_FREQ_HZ   5000
#define MOTOR_PWM_RES       LEDC_TIMER_10_BIT
#define MOTOR_PWM_MAX_DUTY  ((1 << 10) - 1)   /* 10-bit */

void motor_init(motor_t *m, gpio_num_t in1, gpio_num_t in2,
                gpio_num_t en_gpio, ledc_channel_t channel)
{
    m->in1 = in1;
    m->in2 = in2;
    m->channel = channel;
    m->speed = 0;

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << in1) | (1ULL << in2),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    ledc_channel_config_t ch_conf = {
        .gpio_num = en_gpio,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = channel,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ch_conf));
}

void motor_set_speed(motor_t *m, int speed)
{
    if (speed > 100) {
        speed = 100;
    } else if (speed < -100) {
        speed = -100;
    }

    if (speed > 0) {
        gpio_set_level(m->in1, 1);
        gpio_set_level(m->in2, 0);
    } else if (speed < 0) {
        gpio_set_level(m->in1, 0);
        gpio_set_level(m->in2, 1);
    } else {
        /* coast: both low */
        gpio_set_level(m->in1, 0);
        gpio_set_level(m->in2, 0);
    }

    int abs_speed = speed < 0 ? -speed : speed;
    uint32_t duty = (uint32_t)abs_speed * MOTOR_PWM_MAX_DUTY / 100;
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, m->channel, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, m->channel));

    m->speed = (int8_t)speed;
    ESP_LOGD(TAG, "ch=%d speed=%d duty=%lu", m->channel, speed, duty);
}

void motor_stop(motor_t *m)
{
    motor_set_speed(m, 0);
}
