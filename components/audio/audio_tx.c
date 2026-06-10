#include <math.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"

#include "i2cdev.h"
#include "audio_tx.h"
#include "logger.h"

#include "freertos/ringbuf.h"

static const char *TAG = "audio_engine";

/* I2C port and GPIOs */
#define I2S_NUM         (0)
#define I2S_BCK_IO      (GPIO_NUM_5)
#define I2S_WS_IO       (GPIO_NUM_25)
#define I2S_DO_IO       (GPIO_NUM_26)
#define I2S_DI_IO       (GPIO_NUM_35)
#define IS2_MCLK_PIN	(GPIO_NUM_0)
#define MCLK_MULTIPLE   (256)           // If not using 24-bit data width, 256 should be enough

static const char err_reason[][30] = {"input param is invalid",
                                        "operation timeout"
                                        };

static i2s_chan_handle_t tx_handle = NULL;
static i2s_chan_handle_t rx_handle = NULL;

uint16_t sample_rate=SAMPLE_RATE;

void configureI2S() {
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true; // Auto clear the legacy data in the DMA buffer
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_handle, &rx_handle));

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        //.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = IS2_MCLK_PIN,
            .bclk = I2S_BCK_IO,
            .ws = I2S_WS_IO,
            .dout = I2S_DO_IO,
            .din = I2S_DI_IO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;

    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_handle, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_handle, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx_handle));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_handle));
}


// TAREA PRINCIPAL audio_tx
extern bool ota_updating;
static void audio_tx() {
    size_t r_size,n_size;
    esp_err_t ret;

    static int16_t buffer[2048];

    static int16_t leftBuffer[1024];
    static int16_t rightBuffer[1024];

    while (1) {
        // check if Over The Air update in process
        if (ota_updating) {
            i2s_channel_disable(tx_handle);
            i2s_channel_disable(rx_handle);
            break;
        }

        // capture audio data from the microphone using I2S
        ret = i2s_channel_read(rx_handle, buffer, sizeof(buffer), &r_size, portMAX_DELAY);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "[audio_tx] i2s read failed, %s", err_reason[ret == ESP_ERR_TIMEOUT]);
            abort();
        }

        // I2S devuelve las muestras intercaladas en canal izq + der, solo se usa el canal izquierdo, por tanto,
        // separo las muestras intercaladas en dos buffers y enviare unicamente el canal izquierdo al ringbuffer
        int samples_read = r_size / sizeof(int16_t);
        int j = 0;
        for (int i = 0; i < samples_read; i += 2) {
            leftBuffer[j] = buffer[i];
            rightBuffer[j] = buffer[i + 1];
            j++;
        }

        // save data on ringbuffer
        // j*sizeof(int16_t) para evitar guardar basura, unicamente guardo samples leidos
        xRingbufferSend(audio_tx_ring_buf, leftBuffer, j*sizeof(int16_t), portMAX_DELAY);

        // transmit the processed audio data through I2S (to DAC speaker)
        /*
        ret = i2s_channel_write(tx_handle, (const char *) buffer, r_size, &n_size, portMAX_DELAY);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "[audio_tx] i2s write failed, %s", err_reason[ret == ESP_ERR_TIMEOUT]);
            abort();
        }
        if (r_size != n_size) {
            ESP_LOGW(TAG, "[audio_tx] %d bytes read but only %d bytes are written", r_size, n_size);
        }
        */
    }
    vTaskDelete(NULL);    
}

bool beep_playing = false;
void beep(int freq_beep, int tiempo_ms) {
    int16_t samples[256];
    size_t bytes_written;
    float phase = 0;
    int amplitud = 5000;
    float phase_increment = (2.0 * M_PI) / SAMPLE_RATE * freq_beep;

    int32_t frames_totales_restantes = (SAMPLE_RATE * tiempo_ms) / 1000;

    while (frames_totales_restantes > 0) {
        beep_playing = true;
        
        // Cada frame ocupa 2 samples (Left y Right) = 4 bytes
        // samples tiene capacidad para 256 elementos = 128 frames
        int frames_a_procesar = (frames_totales_restantes > 128) ? 128 : frames_totales_restantes;

        for (int i = 0; i < frames_a_procesar * 2; i+=2) {
            int16_t val = (int16_t)(sin(phase) * amplitud);
            samples[i] = val;       // Left
            samples[i+1] = val;     // Right
            
            phase += phase_increment;
            if (phase >= 2.0 * M_PI) {
                phase -= 2.0 * M_PI;
            }
        }

        size_t bytes_a_escribir = frames_a_procesar * 2 * sizeof(int16_t);

        i2s_channel_write(tx_handle, samples, bytes_a_escribir, &bytes_written, portMAX_DELAY);

        frames_totales_restantes -= frames_a_procesar;
    }
    beep_playing = false;
}

void beep_confirmacion(){
    beep(880, 250);
    beep(1320,250);
}


RingbufHandle_t audio_rx_ring_buf = NULL;
RingbufHandle_t audio_tx_ring_buf = NULL;

static void audio_rx() {
    esp_err_t ret;

    bool is_buffering = true;
    const size_t PREFILL_THRESHOLD = 22050;
    
    // reservo 8k para buffer de salida i2s hacia el dac
    const size_t MAX_STEREO_BYTES = 8192; 
    int16_t *bufferStereo = (int16_t *)malloc(MAX_STEREO_BYTES);

    // silencio para mantener dac estable cuando no se use
    int16_t silence[512] = {0}; 

    if (bufferStereo == NULL) {
        ESP_LOGE(TAG, "Error: Sin memoria para bufferStereo");
        vTaskDelete(NULL);
    }

    while (1) {
        if (ota_updating) {
            i2s_channel_disable(tx_handle);
            i2s_channel_disable(rx_handle);
            break;
        }

        /*
            ALGORITMO DE STREAMING CON JITTER BUFFER
        */
        if (is_buffering) { // --- BUFFERING ---
            size_t bytes_on_buffer;
            vRingbufferGetInfo(audio_rx_ring_buf, NULL, NULL, NULL, NULL, &bytes_on_buffer);

            if (bytes_on_buffer >= PREFILL_THRESHOLD) {     // compruebo si tengo datos suficientes para volver a estado playing
                ESP_LOGI(TAG, "[audio_rx] buffering completed with %d bytes", bytes_on_buffer);
                is_buffering = false; 
            }else{      // mientras buffering, reproduzco silencio en el codec para evitar ruidos
                if(!beep_playing){
                    size_t bytes_written;
                    i2s_channel_write(tx_handle, silence, sizeof(silence), &bytes_written, portMAX_DELAY);
                    vTaskDelay(pdMS_TO_TICKS(5));
                }
                continue; 
            }
        }else{ // --- PLAYING ---
            size_t audio_bytes;
            int16_t *buffer = (int16_t *)xRingbufferReceiveUpTo(audio_rx_ring_buf, &audio_bytes, pdMS_TO_TICKS(10), 1024);
            
            // si buffer se queda sin datos se vuelve al estado de buffering
            if (buffer == NULL) {
                ESP_LOGW(TAG, "{audio_rx] buffer underrun, changing state to buffering...");
                is_buffering = true;

            }else{
                // overflow control
                int samples_read = audio_bytes / sizeof(int16_t);
                size_t out_bytes = samples_read * 2 * sizeof(int16_t);

                if (out_bytes > MAX_STEREO_BYTES) {
                    samples_read = (MAX_STEREO_BYTES / 2) / sizeof(int16_t);
                    out_bytes = MAX_STEREO_BYTES;
                }

                // llenado del buffer de salida al dac
                for (int i = 0; i < samples_read; i++) {
                    bufferStereo[i*2] = buffer[i];    
                    bufferStereo[(i*2)+1] = 0x00;       
                }

                size_t bytes_written;
                if(!beep_playing){
                    ret = i2s_channel_write(tx_handle, bufferStereo, out_bytes, &bytes_written, portMAX_DELAY);  
                }
                if (ret != ESP_OK) {
                    ESP_LOGE(TAG, "[audio_rx] Error I2S: %d", ret);
                }
                
                vRingbufferReturnItem(audio_rx_ring_buf, (void *)buffer);
            }
        }
    }
    free(bufferStereo);
    vTaskDelete(NULL);    
}

esp_err_t audio_task_init() {

    // CONFIGURA I2S ESP32 - CODEC ES8388
    configureI2S();


    // INCIALIZAR BUFFER DE RECEPCION
    size_t tam = 8 * 1024 * 128;
    audio_rx_ring_buf = xRingbufferCreateWithCaps(tam, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
    // xRingbufferCreateStatic para usar la memoria RAM externa, usar con heap_caps_malloc
    // xRingbufferCreateStatic tienes que gestionar puntero, WithCaps lo hace automatico usando la RAM indicada por parametro
    if (audio_rx_ring_buf == NULL) {
        ESP_LOGE(TAG, "[audio_task_init]: Error creating buffer rx...");
        return ESP_ERR_NO_MEM;
    }

    // INCIALIZAR BUFFER DE TRANSMISION
    audio_tx_ring_buf = xRingbufferCreateWithCaps(tam, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
    if (audio_tx_ring_buf == NULL) {
        ESP_LOGE(TAG, "[audio_task_init]: Error creating buffer tx...");
        return ESP_ERR_NO_MEM;
    }

    // TAREA TRANSIMISION TX
	xTaskCreate(&audio_tx, "audio_engine_tx", 8192, NULL, tskIDLE_PRIORITY+7, NULL);
    ESP_LOGI(TAG,"[audio_task_init]: Starting task: audio_tx");

    // TAREA RECEPCION RX
	xTaskCreate(&audio_rx, "audio_engine_rx", 4096, NULL, tskIDLE_PRIORITY+8, NULL);
    ESP_LOGI(TAG,"[audio_task_init]: Starting task: audio_rx");

    return ESP_OK;
}
