#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"
#include "driver/usb_serial_jtag.h"
#include "esp_vfs_dev.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "lwip/sockets.h"

#include "motor.h"

static const char *TAG = "tiny_car";

/* ---------------------------------------------------------------------------
 * Pin map (ESP32-S3, L298N)
 *   Motor A (left):  ENA = GPIO4 (PWM), IN1 = GPIO5, IN2 = GPIO6
 *   Motor B (right): ENB = GPIO7 (PWM), IN3 = GPIO8, IN4 = GPIO9
 * ------------------------------------------------------------------------- */
#define MOTOR_A_EN    GPIO_NUM_4
#define MOTOR_A_IN1   GPIO_NUM_5
#define MOTOR_A_IN2   GPIO_NUM_6

#define MOTOR_B_EN    GPIO_NUM_7
#define MOTOR_B_IN1   GPIO_NUM_8
#define MOTOR_B_IN2   GPIO_NUM_9

/* Wireless control: the car starts its own WiFi AP; a host script connects
 * to it and sends the same text commands over UDP. */
#define CAR_WIFI_SSID   "tiny_car"
#define CAR_WIFI_PASS   "tinycar123"
#define CAR_UDP_PORT    3333

/* If a network-driven command is older than this, stop the motors
 * (link lost / host script died). Console commands are exempt. */
#define NET_CMD_TIMEOUT_MS  500

static motor_t s_motor_a;
static motor_t s_motor_b;

static TickType_t s_last_net_cmd_tick;
static bool s_drive_from_net;

static void pwm_timer_init(void)
{
    ledc_timer_config_t timer_conf = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_conf));
}

static void print_help(void)
{
    printf(
        "tiny_car commands (one per line, <CR> or <LF> terminated):\n"
        "  M <0|1> <speed>   set motor 0 (A/left) or 1 (B/right), speed -100..100\n"
        "  D <left> <right>  drive both motors, speeds -100..100\n"
        "  STOP              stop both motors\n"
        "  STATUS            print current speeds\n"
        "  HELP              show this message\n"
        "positive = forward, negative = reverse\n");
}

static void handle_command(char *line, bool from_net)
{
    /* strip trailing CR/LF and leading whitespace */
    line[strcspn(line, "\r\n")] = '\0';
    while (isspace((unsigned char)*line)) {
        line++;
    }
    if (*line == '\0') {
        return;
    }

    char cmd[8] = {0};
    int a = 0, b = 0;
    int n = sscanf(line, "%7s %d %d", cmd, &a, &b);

    for (char *p = cmd; *p; p++) {
        *p = (char)toupper((unsigned char)*p);
    }

    if (strcmp(cmd, "M") == 0 && n >= 3) {
        if (a == 0) {
            motor_set_speed(&s_motor_a, b);
            printf("OK M0=%d\n", s_motor_a.speed);
        } else if (a == 1) {
            motor_set_speed(&s_motor_b, b);
            printf("OK M1=%d\n", s_motor_b.speed);
        } else {
            printf("ERR motor index must be 0 or 1\n");
        }
        if (from_net) {
            s_last_net_cmd_tick = xTaskGetTickCount();
            s_drive_from_net = true;
        }
    } else if (strcmp(cmd, "D") == 0 && n >= 3) {
        motor_set_speed(&s_motor_a, a);
        motor_set_speed(&s_motor_b, b);
        printf("OK M0=%d M1=%d\n", s_motor_a.speed, s_motor_b.speed);
        if (from_net) {
            s_last_net_cmd_tick = xTaskGetTickCount();
            s_drive_from_net = true;
        }
    } else if (strcmp(cmd, "STOP") == 0) {
        motor_stop(&s_motor_a);
        motor_stop(&s_motor_b);
        s_drive_from_net = false;
        printf("OK STOP\n");
    } else if (strcmp(cmd, "STATUS") == 0) {
        printf("M0=%d M1=%d\n", s_motor_a.speed, s_motor_b.speed);
    } else if (strcmp(cmd, "HELP") == 0 || strcmp(cmd, "?") == 0) {
        print_help();
    } else {
        printf("ERR unknown command '%s' (try HELP)\n", cmd);
    }
}

static void console_task(void *arg)
{
    char line[64];
    size_t len = 0;

    print_help();
    printf("tiny_car ready\n> ");
    while (1) {
        int c = getchar();
        if (c == EOF) {
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (c == '\r' || c == '\n') {
            if (len == 0) {
                continue;    /* empty line or the second half of CRLF */
            }
            putchar('\n');
            line[len] = '\0';
            handle_command(line, false);
            len = 0;
            printf("> ");
            fflush(stdout);
        } else if (c == '\b' || c == 0x7f) {
            if (len > 0) {
                len--;
                printf("\b \b");
                fflush(stdout);
            }
        } else if (len < sizeof(line) - 1) {
            line[len++] = (char)c;
            putchar(c);
            fflush(stdout);
        }
        /* line full: drop extra characters until Enter */
    }
}

static void wifi_ap_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    wifi_config_t ap_cfg = {
        .ap = {
            .ssid = CAR_WIFI_SSID,
            .ssid_len = strlen(CAR_WIFI_SSID),
            .password = CAR_WIFI_PASS,
            .channel = 1,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = 2,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "WiFi AP started: SSID=%s (ip 192.168.4.1, udp port %d)",
             CAR_WIFI_SSID, CAR_UDP_PORT);
}

static void udp_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket() failed: errno %d", errno);
        vTaskDelete(NULL);
    }

    struct sockaddr_in listen_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(CAR_UDP_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&listen_addr, sizeof(listen_addr)) < 0) {
        ESP_LOGE(TAG, "bind() failed: errno %d", errno);
        close(sock);
        vTaskDelete(NULL);
    }
    ESP_LOGI(TAG, "udp command server listening on port %d", CAR_UDP_PORT);

    char buf[64];
    while (1) {
        int len = recvfrom(sock, buf, sizeof(buf) - 1, 0, NULL, NULL);
        if (len > 0) {
            buf[len] = '\0';
            handle_command(buf, true);
        }
    }
}

static void watchdog_task(void *arg)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (s_drive_from_net &&
            (xTaskGetTickCount() - s_last_net_cmd_tick) > pdMS_TO_TICKS(NET_CMD_TIMEOUT_MS)) {
            motor_stop(&s_motor_a);
            motor_stop(&s_motor_b);
            s_drive_from_net = false;
            ESP_LOGW(TAG, "net command timeout, motors stopped");
        }
    }
}

void app_main(void)
{
    /* Switch the USB-Serial-JTAG console to the buffered driver: without this
     * the vfs does raw non-blocking FIFO reads and stdio (fgets/getchar)
     * sees spurious EOFs, delivering partial lines instead of blocking
     * until a full line arrives. */
    usb_serial_jtag_driver_config_t usj_cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usj_cfg));
    esp_vfs_usb_serial_jtag_use_driver();

    setvbuf(stdout, NULL, _IONBF, 0);

    pwm_timer_init();
    motor_init(&s_motor_a, MOTOR_A_IN1, MOTOR_A_IN2, MOTOR_A_EN, LEDC_CHANNEL_0);
    motor_init(&s_motor_b, MOTOR_B_IN1, MOTOR_B_IN2, MOTOR_B_EN, LEDC_CHANNEL_1);
    ESP_LOGI(TAG, "motors initialized");

    wifi_ap_init();

    xTaskCreate(console_task, "console", 4096, NULL, 5, NULL);
    xTaskCreate(udp_task, "udp", 4096, NULL, 5, NULL);
    xTaskCreate(watchdog_task, "watchdog", 2048, NULL, 5, NULL);
}
