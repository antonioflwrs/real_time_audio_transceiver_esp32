#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_freertos_hooks.h"
#include "freertos/semphr.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "logger.h"
#include "stflash.h"
#define TAG "stflash"

static esp_err_t read_param_u32(nvs_handle_t handle, char *item, uint32_t *value, uint32_t defecto) {
    
    esp_err_t err = nvs_get_u32(handle, item, value);
    switch (err) {
        case ESP_OK:
            break;
        case ESP_ERR_NVS_NOT_FOUND:
        *value = defecto;
            nvs_set_u32(handle, item, defecto);
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t read_param_u8(nvs_handle_t handle, char *item, uint8_t *value, uint8_t defecto) {

    esp_err_t err = nvs_get_u8(handle, item, value);
    switch (err) {
        case ESP_OK:
            break;
        case ESP_ERR_NVS_NOT_FOUND:
            *value = defecto;
            nvs_set_u8(handle, item, defecto);
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t read_param_bool(nvs_handle_t handle, char *item, bool *value, bool defecto) {
    uint8_t tmp;

    esp_err_t err = nvs_get_u8(handle, item, &tmp);
    switch (err) {
        case ESP_OK:
            *value = (tmp)?true:false;
            break;
        case ESP_ERR_NVS_NOT_FOUND:
            *value = defecto;
            nvs_set_u8(handle, item, (defecto)?1:0);
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t read_param_i16(nvs_handle_t handle, char *item, int16_t *value, int16_t defecto) {

    esp_err_t err = nvs_get_i16(handle, item, value);
    switch (err) {
        case ESP_OK:
            break;
        case ESP_ERR_NVS_NOT_FOUND:
            *value = defecto;
            nvs_set_i16(handle, item, defecto);
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t read_param_u16(nvs_handle_t handle, char *item, uint16_t *value, uint16_t defecto) {

    esp_err_t err = nvs_get_u16(handle, item, value);
    switch (err) {
        case ESP_OK:
            break;
        case ESP_ERR_NVS_NOT_FOUND:
            *value = defecto;
            nvs_set_u16(handle, item, defecto);
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t read_param_i32(nvs_handle_t handle, char *item, int32_t *value, int32_t defecto) {

    esp_err_t err = nvs_get_i32(handle, item, value);
    switch (err) {
        case ESP_OK:
            break;
        case ESP_ERR_NVS_NOT_FOUND:
            *value = defecto;
            nvs_set_i32(handle, item, defecto);
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t write_param_u32(nvs_handle_t handle, char *item, uint32_t *value, uint32_t actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_u32(handle, item, actual);
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
        *value = actual;
    }
    return err;
}

static esp_err_t write_param_u8(nvs_handle_t handle, char *item, uint8_t *value, uint8_t actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_u8(handle, item, actual);
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
        *value = actual;
    }
    return err;
}

static esp_err_t write_param_bool(nvs_handle_t handle, char *item, bool *value, bool actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_u8(handle, item, (actual)?1:0);
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
        *value = actual;
    }
    return err;
}


static esp_err_t write_param_i16(nvs_handle_t handle, char *item, int16_t *value, int16_t actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_i16(handle, item, actual);
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
        *value = actual;
    }
    return err;
}


static esp_err_t write_param_u16(nvs_handle_t handle, char *item, uint16_t *value, uint16_t actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_u16(handle, item, actual);
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
        *value = actual;
    }
    return err;
}

static esp_err_t write_param_i32(nvs_handle_t handle, char *item, int32_t *value, int32_t actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_i32(handle, item, actual);
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
    *value = actual;
    }
    return err;
}

static esp_err_t read_param_float(nvs_handle_t handle, char *item, float *value, float defecto) {
    size_t len = sizeof(float);
    esp_err_t err = nvs_get_blob(handle, item, value, &len);
    switch (err) {
        case ESP_OK:
            break;
        case ESP_ERR_NVS_NOT_FOUND:
            *value = defecto;
            nvs_set_blob(handle, item, &defecto, sizeof(float));
            break;
        default:
            ESP_LOGI(TAG, "Error (%s) reading!\n", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t write_param_float(nvs_handle_t handle, char *item, float *value, float actual) {
    esp_err_t err = ESP_FAIL;

    if (*value != actual) {
        err = nvs_set_blob(handle, item, &actual, sizeof(float));
        switch (err) {
            case ESP_OK:
                break;
            default:
                ESP_LOGI(TAG, "Error (%s) writing!\n", esp_err_to_name(err));
        }
        *value = actual;
    }
    return err;
}

static main_config tmp_config;

void config_load(main_config *config) {
    //ESP_ERROR_CHECK(nvs_flash_erase());
    //  Initialize NVS
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)  {
        // NVS partition was truncated and needs to be erased
        // Retry nvs_flash_init
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    nvs_handle_t my_handle;
    err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "Error (%s) opening NVS handle!", esp_err_to_name(err));
    } else {
        // Read Write
        //        ESP_LOGI(TAG, "Reading NVS data ... ");
        read_param_u16(my_handle, "frequency", &config->frequency, 50);
        read_param_u16(my_handle, "amplitude", &config->amplitude, 50);
        read_param_u16(my_handle, "sample_rate", &config->sample_rate, 11000);
        read_param_u8(my_handle, "pga", &config->pga, 8);
        read_param_float(my_handle, "inter1", &config->inter1, 1.0);
        read_param_float(my_handle, "inter2", &config->inter2, 0.0);
        read_param_float(my_handle, "inter3", &config->inter3, 1.0);
        read_param_float(my_handle, "inter4", &config->inter4, 0.0);
        }
    // Commit written value.
    nvs_commit(my_handle);
    // Close
    nvs_close(my_handle);
    memcpy(&tmp_config, config, sizeof(main_config));
}

void config_store(main_config *config) {
//    xSemaphoreTake(xSemConfig, portMAX_DELAY);

    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "Error (%s) opening NVS handle!", esp_err_to_name(err));
    } else {
    // Read Write
    //        ESP_LOGI(TAG, "Writing NVS data ... ");
    write_param_u16(my_handle, "frequency", &tmp_config.frequency, config->frequency);
    write_param_u16(my_handle, "amplitude", &tmp_config.amplitude, config->amplitude);
    write_param_u16(my_handle, "sample_rate", &tmp_config.sample_rate, config->sample_rate);    
    write_param_u8(my_handle, "pga", &tmp_config.pga, config->pga);
    write_param_float(my_handle, "inter1", &tmp_config.inter1, config->inter1);
    write_param_float(my_handle, "inter2", &tmp_config.inter2, config->inter2);
    write_param_float(my_handle, "inter3", &tmp_config.inter3, config->inter3);
    write_param_float(my_handle, "inter4", &tmp_config.inter4, config->inter4);
    // Commit written value.
    nvs_commit(my_handle);
    // Close
    nvs_close(my_handle);
    }
//    xSemaphoreGive(xSemConfig);
}
