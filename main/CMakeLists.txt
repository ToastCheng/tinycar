idf_component_register(SRCS "main.c" "motor.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_driver_ledc esp_driver_gpio esp_driver_usb_serial_jtag vfs
                             esp_wifi esp_netif nvs_flash)
