/*
 * ntp_time.c
 *
 *  Created on: 15 de dic. de 2017
 *      Author: ea7ee
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <sys/unistd.h>
#include <sys/stat.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"


#include "esp_wifi.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_event.h"
#include "esp_sntp.h"
#include "nvs_flash.h"
#include "nvs.h"
//#include "lwip/apps/sntp.h"
#include "ntp_time.h"
#include "wifi_sta.h"
#include "log_time.h"
#include "logger.h"

#define TAG "ntp_time"

bool rtc_installed=false;

void initialize_sntp(void);

int ntp_interval;
int last_ntp_epoch;

nvs_handle my_handle;

esp_err_t obtain_time(void)
{
    time_t now = 0;

    struct tm timeinfo = { 0 };
    int retry = 0;
    const int retry_count = 10;

    //init_wifi();
	ESP_LOGI(TAG, "Waiting to get WIFI");
    // espera a que la wifi este lista
    wifi_wait_until_conected();
	ESP_LOGI(TAG, "Connected to WIFI");
	if (wifi_sta_is_AP()) return ESP_FAIL;

	/* convert to unix time structure */
	timeinfo.tm_year = 1970 - 1900;
	const struct timeval tv = {mktime(&timeinfo), 0};
	settimeofday(&tv,NULL);	

    initialize_sntp();

    // wait for time to be set
    while(timeinfo.tm_year < (2016 - 1900) && (++retry < retry_count)) {
    	ESP_LOGI(TAG, "Waiting for system time to be set... (%d/%d).\n", retry, retry_count);
        vTaskDelay(pdMS_TO_TICKS(6000));
        time(&now);		
        localtime_r(&now, &timeinfo);
    }
    if (timeinfo.tm_year < (2016 - 1900)) return ESP_FAIL;
    else return ESP_OK;
}

void initialize_sntp(void)
{
//	if ( sntp_enabled() ) sntp_stop();
	ESP_LOGI(TAG,"Initializing SNTP.\n");
	esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
	esp_sntp_setservername(0, "pool.ntp.org");
	esp_sntp_init();		
}

int8_t utc_to_tz(struct tm *time);

esp_err_t init_time(bool update_time, i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio) {
	time_t now;
	struct tm timeinfo;
	char *strftime_buf;

    strftime_buf = (char *) GET_MEM(SIZE_STR_TIME);
    if (!strftime_buf) {
		ESP_LOGE(TAG, "%s",err_mem);
        return ESP_ERR_NO_MEM;
    }		

	setenv("TZ", "UTC", 1);
	tzset();
	if (port>=0) {
		rtc_installed=true;
    	// Init RTC
    	init_rtc(port,sda_gpio,scl_gpio);

    	// Read RTC
    	rtc_to_now();
	}

	if (update_time && !wifi_sta_is_AP()) {
		ESP_LOGI(TAG, "Connecting to WiFi and getting time over NTP.\n");
		int ret=obtain_time();
		if (ret != ESP_OK) {
			ESP_LOGI(TAG, "Error obtaining time.\n");
			free(strftime_buf);
			return ret;
		}
	if (rtc_installed) now_to_rtc();
	}
	
	time(&now);
	localtime_r(&now, &timeinfo);
	utc_to_tz(&timeinfo);
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	ESP_LOGI(TAG,"The current date/time is: %s.",strftime_buf);

	free(strftime_buf);
	return ESP_OK;
}

esp_err_t ntp_update(void){
	time_t now;
	struct tm timeinfo;
	esp_err_t ret;
	char *strftime_buf;

    strftime_buf = (char *) GET_MEM(SIZE_STR_TIME);
    if (!strftime_buf) {
		ESP_LOGE(TAG, "%s",err_mem);
        return ESP_ERR_NO_MEM;
    }	
		
    ESP_LOGI(TAG, "Connecting to WiFi and getting time over NTP.\n");
    ret=obtain_time();
    if (ret != ESP_OK) {
        ESP_LOGI(TAG, "Error obtaining time.\n");
		free(strftime_buf);
        return ret;
    }
    if (rtc_installed) now_to_rtc();

	localtime_r(&now, &timeinfo);
	utc_to_tz(&timeinfo);
	strftime(strftime_buf, SIZE_STR_TIME, "%c", &timeinfo);
	ESP_LOGI(TAG,"The current date/time is: %s.",strftime_buf);
	free(strftime_buf);

	return ESP_OK;
}