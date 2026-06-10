/*
 * logger.h
 *
 *  Created on: 15 de dic. de 2017
 *      Author: ea7ee
 */

#ifndef _LOGGING_H_
#define _LOGGING_H_ 

#include <hal/gpio_types.h>
#include <hal/i2c_types.h>
#include <time.h>

extern const char *err_mem;
#define SIZE_STR_TIME 64U

/**
 * @brief Logger Driver Init
 *
 * @param update_time true if connection, port I2C controller, sda_gpio PIN for SDA RTC, scl_gpio PIN for SCL RTC
 *
 * @return
 *     - ESP_OK Success
 *     - ESP_FAIL Error
 */
esp_err_t logger_init (bool update_time, i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio);

/**
 * @brief Logger output 
 *
 * @param dbg_lvl string for module, fmt format string, parameters...
 *
 * @return
 *     - ESP_OK Success
 *     - ESP_FAIL Error
 */
esp_err_t ESP_LOGC(const char* dbg_lvl, char *fmt, ...);


/**
 * @brief update RTC by NTP 
 *
 * @param no parameters
 *
 * @return
 *     - ESP_OK Success
 *     - ESP_FAIL Error
 */
esp_err_t ntp_update(void);


/**
 * @brief Storate mounted or not
 *
 * @param no parameters
 *
 * @return
 *     - True Storage mounted (can be sspifs or sdcard)
 *     - False Storage not mounted
 */
bool Storage_active(void);

/**
 * @brief Spiffs or sdcard partition
 *
 * @param no parameters
 *
 * @return
 *     - True Storage is a spiffs partition
 *     - False Storage is a sdcard vfat partition
 */
bool SPIFFS_partition(void);


/**
 * @brief get name of logfile
 *
 * @param no parameters
 *
 * @return
 *     - Pointer to string contain name of logfile, only valid if storage is active
 */
char *get_logfile(void);

/**
 * @brief get size of FATFILESYSTEM
 *
 * @param no parameters
 *
 * @return
 *     - Pointer to string contain size of fat filesystem, only valid if sdcard mounted
 */
char *get_sizefat(void);

/**
 * @brief get base path of storage
 *
 * @param no parameters
 *
 * @return
 *     - Pointer to string contain base path of storage, only valid if storage is active
 */
char *get_basepath(void);

int8_t tz_to_utc(struct tm *time);

int8_t utc_to_tz(struct tm *time);

void hex_dump(char *legend, uint8_t *buffer2, int len);

esp_err_t logger_format_spiffs(void);

esp_err_t print_real_time_stats(int xTicksToWait, esp_err_t (*print)(char *));

void str_lower(char *cad);

#ifdef CONFIG_SPIRAM
 // #error USING SPIRAM
  #define GET_MEM(x) heap_caps_malloc((x), MALLOC_CAP_SPIRAM)
#else
 // #error USING MALLOC
  #define GET_MEM(x) malloc(x)
#endif

#endif /* MAIN_SD_LOGGING_H_ */
