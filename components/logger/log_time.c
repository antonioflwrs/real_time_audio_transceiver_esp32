#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <stdbool.h>
#include "esp_log.h"
#include "esp_err.h"
#include "ds3231.h"
#include "pcf85263.h"
#include "log_time.h"
#include "logger.h"

#define TAG "log_time"

i2c_dev_t dev;
bool has_3231 = false;
bool has_85263 = true;

esp_err_t now_to_rtc(void) {
	struct tm timeinfo;
//	char *strftime_buf;
	time_t now;
	esp_err_t ret=ESP_OK;

    // strftime_buf = (char *) GET_MEM(SIZE_STR_TIME);
    // if (!strftime_buf) {
	// 	ESP_LOGE(TAG, "%s",err_mem);
    //     return ESP_ERR_NO_MEM;
    // }

   // ESP_LOGI(TAG,"Escribiendo RTC....\n");
	time(&now);	
	localtime_r(&now, &timeinfo);
    if (has_3231) ret = ds3231_set_time(&dev, &timeinfo);
	else if (has_85263) ret = pcf85263_set_time(&dev, &timeinfo);
	if (ret!=ESP_OK) {
		ESP_LOGI(TAG,"Error escribiendo RTC.");
		//free(strftime_buf);
		return ret;
	}
  //utc_to_tz(&timeinfo);
  //strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
  //ESP_LOGI(TAG,"The current date/time is: %s.",strftime_buf);  
  //free(strftime_buf);	
  return ESP_OK;
}

esp_err_t rtc_to_now(void){
	esp_err_t ret=ESP_OK;
	time_t epoch;
	struct tm timeinfo;
	time_t now;
	char *strftime_buf;

     strftime_buf = (char *) GET_MEM(SIZE_STR_TIME);
     if (!strftime_buf) {
	 	ESP_LOGE(TAG, "%s",err_mem);
         return ESP_ERR_NO_MEM;
     }

	time(&now);	
	localtime_r(&now, &timeinfo);
	utc_to_tz(&timeinfo);
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	ESP_LOGI(TAG,"The previous date/time was: %s.",strftime_buf);
  	if (has_3231) ds3231_get_time(&dev, &timeinfo);
	else if (has_85263) ret = pcf85263_get_time(&dev, &timeinfo);
	
    if (has_3231) ret = ds3231_get_time(&dev, &timeinfo);
	else if (has_85263) ret = pcf85263_get_time(&dev, &timeinfo);
	if (ret!=ESP_OK) {
		ESP_LOGI(TAG,"RTC read Error.");
		return ret;
	}
	epoch=mktime(&timeinfo);
	//ESP_LOGI(TAG,"Epoch: %ld.",(uint32_t)epoch);

	//utc_to_tz(&timeinfo);
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	ESP_LOGI(TAG,"The read from RTC date/time is: %s.",strftime_buf);

	struct timeval tv;
	tv.tv_sec = epoch;
	tv.tv_usec = 0;

	settimeofday(&tv,NULL);

	time(&now);	
	localtime_r(&now, &timeinfo);	
	utc_to_tz(&timeinfo);	
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	ESP_LOGI(TAG,"The fixed in NOW date/time is: %s.",strftime_buf);
	free(strftime_buf);
	return ESP_OK;
}

esp_err_t init_rtc(i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio) {
	esp_err_t ret;

	ret = i2cdev_test(port, DS3231_ADDR, sda_gpio, scl_gpio);
	if (ret==ESP_OK) has_3231 = true;
	ret = i2cdev_test(port, PCF85263_I2C_ADDRESS, sda_gpio, scl_gpio);
	if (ret==ESP_OK) has_85263 = true;
	if (has_3231 || has_85263) {
		memset(&dev, port, sizeof(i2c_dev_t));
		ESP_LOGI(TAG,"RTC Initializing.");
		if (has_3231) ds3231_init_desc(&dev, port, sda_gpio, scl_gpio);
		else if (has_85263) pcf85263_init_desc(&dev, port, sda_gpio, scl_gpio);
		return ESP_OK;
	} else {
		ESP_LOGI(TAG,"RTC Not Found.");
		return ESP_FAIL;
	}
}
