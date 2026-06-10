#ifndef __log_time_h_
#define __log_time_h_

#define SECONDS_FROM_1970_TO_2000 946684800

#include <hal/gpio_types.h>
#include <hal/i2c_types.h>

//uint8_t inp2toi(char *cmd, const uint16_t seek);

esp_err_t rtc_to_now(void);
esp_err_t now_to_rtc(void);
esp_err_t init_rtc(i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio);

#endif
