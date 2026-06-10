/**
 * @file i2cdev.c
 *
 * ESP-IDF I2C master thread-safe functions for communication with I2C slave
 *
 * Copyright (C) 2018 Ruslan V. Uss <https://github.com/UncleRus>
 *
 * MIT Licensed as described in the file LICENSE
 */
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include "i2cdev.h"

static const char *TAG = "I2CDEV";

typedef struct {
    SemaphoreHandle_t lock;
    i2c_master_bus_config_t bus_cfg;
    i2c_master_bus_handle_t bus_handle;
    bool installed;
} i2c_port_state_t;

static i2c_port_state_t states[I2C_NUM_MAX];

#define SEMAPHORE_TAKE(port) do { \
        if (!xSemaphoreTake(states[port].lock, CONFIG_I2CDEV_TIMEOUT / portTICK_PERIOD_MS)) \
        { \
            ESP_LOGE(TAG, "Could not take port mutex %d", port); \
            return ESP_ERR_TIMEOUT; \
        } \
        } while (0)

#define SEMAPHORE_GIVE(port) do { \
        if (!xSemaphoreGive(states[port].lock)) \
        { \
            ESP_LOGE(TAG, "Could not give port mutex %d", port); \
            return ESP_FAIL; \
        } \
        } while (0)

esp_err_t i2cdev_init()
{
    memset(states, 0, sizeof(states));

    for (int i = 0; i < I2C_NUM_MAX; i++)
    {
        states[i].lock = xSemaphoreCreateMutex();
        if (!states[i].lock)
        {
            ESP_LOGE(TAG, "Could not create port mutex %d", i);
            return ESP_FAIL;
        }
    }

    return ESP_OK;
}

esp_err_t i2cdev_test(i2c_port_t port, uint8_t i2c_addr, gpio_num_t sda_gpio, gpio_num_t scl_gpio) {
    i2c_master_bus_handle_t bus_handle;
    esp_err_t ret=ESP_OK;

    i2c_master_bus_config_t i2c_bus_config = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = port,
        .scl_io_num = scl_gpio,
        .sda_io_num = sda_gpio,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_config, &bus_handle));
    // The i2c_scanner uses the return value of
    // the i2c_master_probe to see if
    // a device did acknowledge to the address.
    ret = i2c_master_probe(bus_handle,i2c_addr,1000U);
    if (ret == ESP_OK) ret = ESP_OK;
    else ret = ESP_FAIL;
    i2c_del_master_bus(bus_handle);
    return ret;
}

esp_err_t i2cdev_scan(i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio) {
    i2c_master_bus_handle_t bus_handle;
    esp_err_t ret;
    uint8_t address, nDevices = 0;  

    i2c_master_bus_config_t i2c_bus_config = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = port,
        .scl_io_num = scl_gpio,
        .sda_io_num = sda_gpio,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_config, &bus_handle));
    ESP_LOGI(TAG,"Scanning...");
    for(address = 1; address < 127; address++ ) {
        // The i2c_scanner uses the return value of
        // the i2c_master_probe to see if
        // a device did acknowledge to the address.
        ret = i2c_master_probe(bus_handle,address,1000U);
        if (ret == ESP_OK) {    
            ESP_LOGI(TAG,"I2C device found at address 0x%02x",address);
            nDevices++;
        } 
    }
    if (nDevices == 0)
    ESP_LOGI(TAG,"No I2C devices found\n");
    else
    ESP_LOGI(TAG,"done\n");

    i2c_del_master_bus(bus_handle);
    return ESP_OK;  
}

esp_err_t i2cdev_done()
{
    for (int i = 0; i < I2C_NUM_MAX; i++)
    {
        if (!states[i].lock) continue;

        if (states[i].installed)
        {
            SEMAPHORE_TAKE(i);
            states[i].installed = false;
            SEMAPHORE_GIVE(i);
        }
        vSemaphoreDelete(states[i].lock);
        states[i].lock = NULL;
    }
    return ESP_OK;
}

esp_err_t i2c_dev_create_mutex(i2c_dev_t *dev)
{
    if (!dev) return ESP_ERR_INVALID_ARG;

    ESP_LOGV(TAG, "[0x%02x at %d] creating mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);

    dev->mutex = xSemaphoreCreateMutex();
    if (!dev->mutex)
    {
        ESP_LOGE(TAG, "[0x%02x at %d] Could not create device mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t i2c_dev_delete_mutex(i2c_dev_t *dev)
{
    if (!dev) return ESP_ERR_INVALID_ARG;

    ESP_LOGV(TAG, "[0x%02x at %d] deleting mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);

    vSemaphoreDelete(dev->mutex);
    return ESP_OK;
}

esp_err_t i2c_dev_take_mutex(i2c_dev_t *dev)
{
    if (!dev) return ESP_ERR_INVALID_ARG;

    ESP_LOGV(TAG, "[0x%02x at %d] taking mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);

    if (!xSemaphoreTake(dev->mutex, CONFIG_I2CDEV_TIMEOUT / portTICK_PERIOD_MS))
    {
        ESP_LOGE(TAG, "[0x%02x at %d] Could not take device mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

esp_err_t i2c_dev_give_mutex(i2c_dev_t *dev)
{
    if (!dev) return ESP_ERR_INVALID_ARG;

    ESP_LOGV(TAG, "[0x%02x at %d] giving mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);

    if (!xSemaphoreGive(dev->mutex))
    {
        ESP_LOGE(TAG, "[0x%02x at %d] Could not give device mutex", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t i2c_setup_device(i2c_dev_t *dev) {
    esp_err_t ret=ESP_FAIL;
    i2c_master_bus_handle_t bus_handle;

    if (dev->bus_cfg.i2c_port >= I2C_NUM_MAX) return ESP_ERR_INVALID_ARG;

    if (!states[dev->bus_cfg.i2c_port].installed) {
        ESP_LOGI(TAG, "Installing I2C bus on port %d", dev->bus_cfg.i2c_port);
        i2c_master_bus_config_t temp;

        memcpy(&temp, &dev->bus_cfg, sizeof(i2c_master_bus_config_t));

        temp.clk_source = I2C_CLK_SRC_DEFAULT;
        temp.glitch_ignore_cnt = 7;
        temp.flags.enable_internal_pullup = true;

        ret = i2c_new_master_bus(&temp, &bus_handle);
        if (ret == ESP_OK) {
            states[dev->bus_cfg.i2c_port].bus_handle = bus_handle;
            ESP_LOGI(TAG, "I2C bus successfully installed on port %d", dev->bus_cfg.i2c_port);
            states[dev->bus_cfg.i2c_port].installed = true;
        } else {
            ESP_LOGE(TAG, "I2C bus was not successfully installed on port %d", dev->bus_cfg.i2c_port);
        }
    } else {
        if (states[dev->bus_cfg.i2c_port].bus_handle) bus_handle = states[dev->bus_cfg.i2c_port].bus_handle;
        else {
            ESP_LOGE(TAG, "I2C bus was not valid on port %d", dev->bus_cfg.i2c_port);
            return ret;
        }
    }
    
    ret = i2c_master_bus_add_device(bus_handle, &(dev->dev_cfg), &(dev->dev_handle));
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "I2C device 0x%02x successfully configured", dev->dev_cfg.device_address);
    } else {
        ESP_LOGI(TAG, "I2C device 0x%02x was not successfully configured", dev->dev_cfg.device_address);
    }
    return ret;
}

esp_err_t i2c_dev_read(const i2c_dev_t *dev, const void *out_data, size_t out_size, void *in_data, size_t in_size)
{
    esp_err_t ret = ESP_FAIL;

    if (!dev || !in_data || !in_size) return ESP_ERR_INVALID_ARG;

    SEMAPHORE_TAKE(dev->bus_cfg.i2c_port);

    ret = i2c_master_transmit_receive(dev->dev_handle, out_data, out_size, in_data, in_size, -1);        
    if (ret != ESP_OK)
        ESP_LOGE(TAG, "Could not read from device [0x%02x at %d]: %d", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port, ret);

    SEMAPHORE_GIVE(dev->bus_cfg.i2c_port);
    return ret;
}

uint8_t __tmp_buf[100];

esp_err_t i2c_dev_write(const i2c_dev_t *dev, const void *out_reg, size_t out_reg_size, const void *out_data, size_t out_size)
{
    esp_err_t ret = ESP_FAIL;
    if (!dev || !out_data || !out_size) return ESP_ERR_INVALID_ARG;
    int16_t len = out_reg_size+out_size;

    SEMAPHORE_TAKE(dev->bus_cfg.i2c_port);

    if (len>100) {
        ESP_LOGE(TAG, "Could not write to device [0x%02x at %d]: %d", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port, ret);
    } else {
        if (out_reg_size) memcpy(__tmp_buf,out_reg,out_reg_size);
        if (out_size) memcpy(__tmp_buf+out_reg_size,out_data,out_size);
        ret = i2c_master_transmit(dev->dev_handle, __tmp_buf , len, -1);
        if (ret != ESP_OK)
            ESP_LOGE(TAG, "Could not write to device [0x%02x at %d]: %d", dev->dev_cfg.device_address, dev->bus_cfg.i2c_port, ret);
    }

    SEMAPHORE_GIVE(dev->bus_cfg.i2c_port);
    return ret;
}

esp_err_t i2c_dev_read_reg(const i2c_dev_t *dev, uint8_t reg,
        void *in_data, size_t in_size)
{
    return i2c_dev_read(dev, &reg, 1, in_data, in_size);
}

esp_err_t i2c_dev_write_reg(const i2c_dev_t *dev, uint8_t reg,
        const void *out_data, size_t out_size)
{
    return i2c_dev_write(dev, &reg, 1, out_data, out_size);
}
