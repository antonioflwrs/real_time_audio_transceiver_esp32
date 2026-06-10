#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <stdbool.h>
#include "driver/gpio.h"
#include "sdkconfig.h"


#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_wifi.h"
#include "esp_log.h"

#include "logger.h"
#include "wifi_sta.h"

#include "audio.h"
#include "es8388.h"
#include "audio_tx.h"
#include "stflash.h"
#include "control.h"

#define TAG "AUDIO"

#define SPIRAM_USE
#define AUDIO_LOG


main_config config;

esp_err_t audio_init(i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio){
    esp_err_t ret = ESP_OK;
    static i2c_dev_t es8388_dev;

    ESP_LOGI(TAG,"Audio initializing v2 ...");

    // Initialice audio codec 
    es8388_init_desc(&es8388_dev, port, sda_gpio, scl_gpio);
    es8388_config(&es8388_dev);    

    // Initialice audio stream tasks
    ret = audio_task_init(); 
    if (ret != ESP_OK){
        ESP_LOGE(TAG,"Error audio_task_init"); 
    }

    // Initialice network audio stream and control tasks
    ret = init_control(&config, &es8388_dev);
    if (ret!=ESP_OK) {
        ESP_LOGE(TAG,"Error init_control"); 
    }

    return ret;  
}
