#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_freertos_hooks.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"
#include "esp_system.h"
#include "esp_log.h"
#include "web_server.h"
#include "tcp_server.h"
#include "udp_server.h"
#include "logger.h"

/* Wifi specific */
#include "esp_mac.h"
#include "wifi_sta.h"
#include "esp_ota_ops.h"
#include "driver/gpio.h"
#include "i2cdev.h"
#include "audio.h"

#define TAG "main" 

/* ============================== */
/* == SELECCION DE PLATAFORMA == */
/* ============================== */

    // PCB CUSTOM: I2C_SDA GPIO21, I2C_SCL GPIO22
    // ESP32 LyraT v4.3: I2C_SDA GPIO18, I2C_SCL GPIO23, ENABLE AMP GPIO21

    // cambiar tambien variable bool lyratv4_3 en es8388.c y en wifi_sta.c, pendiente de refactorizar codigo
    //#define BOARD_CUSTOM
    #define BOARD_LYRAT_V4_3

    // pines i2c segun plataforma
    #if defined(BOARD_CUSTOM)
        #define I2C_SDA GPIO_NUM_21
        #define I2C_SCL GPIO_NUM_22
    #elif defined(BOARD_LYRAT_V4_3)
        #define I2C_SDA GPIO_NUM_18
        #define I2C_SCL GPIO_NUM_23
        #define AMP_GPIO GPIO_NUM_21
    #else
        #error "Selecciona una plataforma"
    #endif

    // en la lyratv4.3 hay que activar el amplificador manualmente
    void habilitar_amplificador(void){
        #if defined(BOARD_LYRAT_V4_3)
            gpio_reset_pin(AMP_GPIO);
            gpio_set_direction(AMP_GPIO, GPIO_MODE_OUTPUT);
            gpio_set_level(AMP_GPIO, 1);
        #endif
    }

/* ============================== */

static esp_err_t websocket(char *buf) {
    ESP_LOGI(TAG, "Recibido: %s.",buf);

    return ESP_OK;
}

void app_main() {
    
    esp_err_t ret;

    habilitar_amplificador();

    // Start Wifi task
    ESP_LOGC(TAG,"Initializing Wifi...");
    ret = init_wifi();
    if (ret != ESP_OK) {
        ESP_LOGC(TAG, "Error init_wifi");
        while(1){
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }    
    
    // Start I2C
    i2cdev_init();
    ret = i2cdev_scan(0, I2C_SDA, I2C_SCL);

    // Start login
    /*
    ESP_LOGI(TAG,"Initializing Loging...");
    ret = logger_init(false, 0, I2C_SDA, I2C_SCL);  // true=update time network, false=not update, -1: not RTC installed, 0: RTC installed
    if (ret != ESP_OK) {
        ESP_LOGC(TAG, "Error logger_init");
        while(1){
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
    */

    // Get running partition info
    esp_app_desc_t app_info;
	const esp_partition_t *it_partition = esp_ota_get_running_partition();
    if (esp_ota_get_partition_description(it_partition, &app_info) != ESP_OK) {
        ESP_LOGC(TAG, "Error retrieving version number.");
        while(1){
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }   

    ESP_LOGC(TAG, "---------------- Initialization started ----------------");
    ESP_LOGC(TAG, "Version: %s.", app_info.version);
    ESP_LOGC(TAG, "Build date: %s time: %s.",app_info.time,app_info.date);
    ESP_LOGI(TAG,"Going tacata blinking....");
    ESP_LOGI(TAG, "current heap size: %ld", esp_get_free_heap_size());


    // Start webserver
    ret=init_webserver(websocket);
	if (ret!=ESP_OK) {
		ESP_LOGE(TAG,"Error init web server.");
	}
    
    // Start audio engine
    ret = audio_init(0, I2C_SDA, I2C_SCL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG,"Error: cannot init subsistem."); 
    }

    while (1){
        ESP_LOGI(TAG, "current heap size: %ld", esp_get_free_heap_size());
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
        
}

