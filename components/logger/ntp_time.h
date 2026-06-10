/*
 * sd_logging.h
 *
 *  Created on: 15 de dic. de 2017
 *      Author: ea7ee
 */

#ifndef MAIN_SD_LOGGING_H_
#define MAIN_SD_LOGGING_H_

#include <hal/gpio_types.h>
#include <hal/i2c_types.h>

esp_err_t init_time(bool update_time, i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio);
esp_err_t obtain_time(void);

#endif /* MAIN_SD_LOGGING_H_ */
