#include "freertos/FreeRTOS.h"
#include "esp_system.h"
// #include "esp_event.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "soc/gpio_sig_map.h"
#include "es8388.h"
#include "string.h"

#define I2C_FREQ_HZ 100000
#define ES8388_ADDR 0x10
#define VOL_DEFAULT 90

bool lyratv4 = true;

#define CHECK_ARG(ARG)                  \
    do                                  \
    {                                   \
        if (!(ARG))                     \
            return ESP_ERR_INVALID_ARG; \
    } while (0)

static const char *TAG = "ES8388";

static esp_err_t es_write_reg(i2c_dev_t *dev, uint8_t reg_add, uint8_t data)
{

    I2C_DEV_TAKE_MUTEX(dev);
    esp_err_t res = i2c_dev_write_reg(dev, reg_add, &data, 1);
    I2C_DEV_GIVE_MUTEX(dev);
    return res;
}

static esp_err_t es_read_reg(i2c_dev_t *dev, uint8_t reg_add, uint8_t *p_data)
{

    I2C_DEV_TAKE_MUTEX(dev);
    esp_err_t res = i2c_dev_read_reg(dev, reg_add, p_data, 1);
    I2C_DEV_GIVE_MUTEX(dev);
    return res;
}

// uint8_t block[60];

// void es8388_read_all(i2c_dev_t *dev) {
// 	printf( "\n\n===================\n\n");
//     for (int i = 0; i < 53; i++) {
//         uint8_t reg = 0;
//         es_read_reg(dev, i, &reg);
//         //ESP_LOGI(TAG, "%x: %x", i, reg);
//         block[i] = reg;
//     }
//     hex_dump("ES8388 REGISTER DUMP",block,53);
// 	printf( "\n\n===================\n\n");
// }

esp_err_t es8388_set_pga_gain(i2c_dev_t *dev, uint8_t gain)
{
    esp_err_t res = ESP_OK;

    if (gain > 8)
        gain = 8;
    res |= es_write_reg(dev, ES8388_ADCCONTROL1, (gain << 4) | gain);

    return res;
}

esp_err_t es8388_set_adc_dac_volume(i2c_dev_t *dev, es_module_t mode, float vol)
{
    esp_err_t res = ESP_OK;
    uint8_t tmp;
    // int16_t volume = (int16_t) vol;
    // if ( volume < 0 || volume > 100 ) {
    //     ESP_LOGW(TAG, "Warning: volume < 0 or > 100\n");
    //     if (volume < 0)
    //         volume = 0;
    //     else
    //         volume = 100;
    // }
    // uint8_t tmp = ((100-volume)*192)/100;     // 0-100 to -96 a 0
    if (mode == ES_MODULE_ADC || mode == ES_MODULE_ADC_DAC)
    {
        // 100% -- 0   0% - 192
        tmp = (uint8_t)((100.0 - vol) * 192) / 100;
        // ESP_LOGI(TAG, "Setting ADC Volume: %02x", tmp );
        res |= es_write_reg(dev, ES8388_ADCCONTROL8, tmp);
        res |= es_write_reg(dev, ES8388_ADCCONTROL9, tmp); // ADC Right Volume=0db
    }
    if (mode == ES_MODULE_DAC || mode == ES_MODULE_ADC_DAC)
    {
        // 100% -- 33   0% - 0
        // 50% a 90%   float a = (vol*40)/100.0 + 50.0;
        // 66% a 100%
        // 75% a 95%
        float a = (vol * 23.8) / 100.0 + 72.8;
        tmp = (uint8_t)(((100.0 - a) * 192.0) / 100.0);
        ESP_LOGI(TAG, "Setting DAC Volume: %02x", tmp);
        res |= es_write_reg(dev, ES8388_DACCONTROL4, tmp);
        res |= es_write_reg(dev, ES8388_DACCONTROL5, tmp);
        // 100% -- 33   0% - 0
        //        tmp = (uint8_t) ((vol*33)/100);

        // res = es_write_reg(dev, ES8388_DACCONTROL24, tmp);
        // res |= es_write_reg(dev, ES8388_DACCONTROL25, tmp);
        // res |= es_write_reg(dev, ES8388_DACCONTROL26, tmp);
        // res |= es_write_reg(dev, ES8388_DACCONTROL27, tmp);
    }
    return res;
}

esp_err_t es8388_set_analog_pass_through(i2c_dev_t *dev, bool enable)
{
    esp_err_t res = ESP_OK;

    if (enable)
    {
        // 1. Seleccionamos LIN2/RIN2 como fuente para el mezclador
        res |= es_write_reg(dev, ES8388_DACCONTROL16, 0b00001001);    // mic sin amplificar left and right
        //res |= es_write_reg(dev, ES8388_DACCONTROL16, 0b00011011);      // adc after mic amplifier left and right

        // 2. Mezcladores: Conectamos SOLO la entrada de línea (0x40) y desconectamos el DAC (I2S) de la mezcla
        res |= es_write_reg(dev, ES8388_DACCONTROL17, 0b01000000);
        res |= es_write_reg(dev, ES8388_DACCONTROL20, 0b01000000);


        // 3. Opcional: Silenciamos el DAC digitalmente para evitar ruidos del bus I2S
        //res |= es8388_set_voice_mute(dev, true);

        ESP_LOGI("ES8388", "Modo Passthrough Analógico: ACTIVADO");
    }
    else
    {
        // Volver al modo normal (Escuchar lo que envía el ESP32 por I2S)
        res |= es_write_reg(dev, ES8388_DACCONTROL17, 0x90); // Solo DAC al Mix L
        res |= es_write_reg(dev, ES8388_DACCONTROL20, 0x90); // Solo DAC al Mix R
        res |= es8388_set_voice_mute(dev, false);

        ESP_LOGI("ES8388", "Modo Passthrough Analógico: DESACTIVADO");
    }
    return res;
}

esp_err_t es8388_init(i2c_dev_t *dev, es_dac_output_t output, es_adc_input_t input)
{
    int res = 0;
    uint8_t v_reg = 0;
    res |= es8388_set_adc_dac_volume(dev, ES_MODULE_DAC, 0.0); // 0%
                                                               
    // *********************************
    // CHIP CONTROL AND POWER MANAGMENT
    // *********************************

        // register 0: CHIP CONTROL 1
            res |= es_write_reg(dev, 0x00, 0b00010010); // Enfr=0,Play&Record Mode,(0x17-both of mic&paly)

        // register 1: CHIP CONTROL 2: low power modes
            res = es_read_reg(dev, 0x01, &v_reg);
            v_reg = (v_reg & 0b11000000) | 0b00000000;  // xx000000, all normal
            res |= es_write_reg(dev, 0x01, v_reg);

        // register 2: CHIP POWER MANAGEMENT
            res |= es_write_reg(dev, 0x02, 0b00000000); // normal all and power up all

        // register 3: ADC POWER MANAGEMENT
            res |= es_write_reg(dev, 0x03, 0b01010000); // left in up, right in down, left adc up, right adc down, mic bias up, bias gen up, normal, normal

        // register 4: DAC POWER MANAGEMENT
            // res |= es_write_reg(dev, ES8388_DACPOWER, output);
            // ESP_LOGI(TAG, "Setting DAC Output: %02x", output );
            // res |= es_write_reg(dev, 0x04, output);

            res = es_read_reg(dev, 0X04, &v_reg);
            v_reg = (v_reg & 0b00000011) | 0b01001000;  // 010010xx, LeftDAC up, RightDAC down, LeftOut1 down, RightOut1 down, LeftOut2 up, RightOut2 down, X, X
            //v_reg = (v_reg & 0b00000011) | 0xFF; // left DAC up, right DAC up, LOUT 1 up, ROUT1 up, LOUT2 up, ROUT2 up
            // no activar todos los dacs y salidas a la vez, en la placa lyrat v4.3 el chip pierde potencia y el altavoz suena muy bajo
            res |= es_write_reg(dev, 0x04, v_reg);

            
        // register 5: CHIP LOW POWER 1, default normal

        // register 6: CHIP LOW POWER 2, default normal

        // register 7: ANALOG VOLTAGE MANAGEMENT

        // register 8: MASTER MODE CONTROL
            res |= es_write_reg(dev, ES8388_MASTERMODE, ES_MODE_SLAVE); // CODEC IN I2S SLAVE MODE


    // *********************************
    //          ADC CONTROL
    // *********************************
        // register 9: ADC CONTROL 1
            // res |= es_write_reg(dev, ES8388_ADCCONTROL1, 0x88); // MIC Left and Right channel PGA gain 24dB
            res |= es_write_reg(dev, ES8388_ADCCONTROL1, 0b10001000); // +24dB gain right and left channel
            //res |= es_write_reg(dev, ES8388_ADCCONTROL1, 0b01110111);   // +21db gain right and left channel 

        // register 10: ADC CONTROL 2
            /*
            ESP_LOGI(TAG, "Setting ADC Input: %02x", input );
            uint8_t reg = 0;
            res = es_read_reg(dev, ES8388_ADCCONTROL2, &reg);
            reg = reg & 0x0f;
            res |= es_write_reg(dev, ES8388_ADCCONTROL2, reg | input);
            */
            // 0b00000011 (1 = bits que no quiero modificar) & 0b01000000 (valor que quiero dar al registro)
            res = es_read_reg(dev, ES8388_ADCCONTROL2, &v_reg);
            if(lyratv4){
                v_reg = (v_reg & 0b00000011) | 0b00000000;              // lyratv4.3,   LIN1-RIN1
            }else{
                v_reg = (v_reg & 0b00000011) | 0b01000000;            // pcb_custom,  010000xx, 01=LIN2 input select, el resto default
            }
            
            res = es_write_reg(dev, ES8388_ADCCONTROL2, v_reg); 

        // register 11: ADC CONTROL 3
            res = es_read_reg(dev, ES8388_ADCCONTROL3, &v_reg);
            v_reg = (v_reg & 0b01100011) | 0b10000000;
            res |= es_write_reg(dev, ES8388_ADCCONTROL3, v_reg);   // 1xx000xx, DS = 1 LIN2-RIN2, MONOMIX = 00 stereo, TRI = 0 normal output

        // register 12: ADC CONTROL 4
            res |= es_write_reg(dev, ES8388_ADCCONTROL4, 0b00001100); // 00 = LeftData = Left ADC, Right Data = Right ADC, 0 = normal polarity, 011 = 16 bits audio data word, 00 = I2S serial audio data format
        
        // register 13: ADC CONTROL 5
            res = es_read_reg(dev, ES8388_ADCCONTROL5, &v_reg);
            v_reg = (v_reg & 0b1100000) | 0b00000010;
            res |= es_write_reg(dev, ES8388_ADCCONTROL5, v_reg); // xx000010 0 = single speed mode, 00010 = 48kHz si MCLK (oscilador) = 12.288MHz
        
        // register 14: ADC CONTROL 6: channel polarity and channel HighPassFilter
            res = es_read_reg(dev, ES8388_ADCCONTROL6, &v_reg);
            v_reg = (v_reg & 0b00001111) | 0b00110000;              // activar HPF en ambos canales
            res |= es_write_reg(dev, ES8388_ADCCONTROL6, v_reg);

        // register 18: ADC CONTROL 10: ALC (automatic level control), PGA maximun gain, PGA minimum gain
            // res |= es_write_reg(dev, ES8388_ADCCONTROL10, 0b00000000); // ALC off

        // ... register 22: ADC CONTROL 14


    // *********************************
    //          DAC CONTROL
    // *********************************

    // register 23: DAC CONTROL 1
        res |= es_write_reg(dev, ES8388_DACCONTROL1, 0b00011000); // 1a 0x18:16bit iis , 0x00:24

    // register 24: DAC CONTROL 2
        res |= es_write_reg(dev, ES8388_DACCONTROL2, 0b00000010); // DACFsMode,SINGLE SPEED; DACFsRatio,256

    // register 25: DAC CONTROL 3
        res |= es_write_reg(dev, ES8388_DACCONTROL3, 0b00100000); // 0x04 mute/0x00 unmute&ramp;DAC unmute and  disabled digital volume control soft ramp

    // register 26: DAC CONTROL 4
        res |= es_write_reg(dev, ES8388_DACCONTROL4, 0b00000000); // 0 -> 0dB, 0xC0 -> -96dB

    // register 27: DAC CONTROL 5
        res |= es_write_reg(dev, ES8388_DACCONTROL5, 0b00000000);

    // register 38: DAC CONTROL 16
        res |= es_write_reg(dev, ES8388_DACCONTROL16, 0b00000000); // 0x00 audio on LIN1&RIN1,  0x09 LIN2&RIN2

    // register 39: DAC CONTROL 17
        res |= es_write_reg(dev, ES8388_DACCONTROL17, 0b10010000); // only left DAC to left mixer enable 0db

    // register 42: DAC CONTROL 20
        res |= es_write_reg(dev, ES8388_DACCONTROL20, 0b10010000); // only right DAC to right mixer enable 0db

    // register 43: DAC CONTROL 21
        res |= es_write_reg(dev, ES8388_DACCONTROL21, 0b10000000); // set internal ADC and DAC use the same LRCK clock, ADC LRCK as internal LRCK

    // register 45: DAC CONTROL 23
        res |= es_write_reg(dev, ES8388_DACCONTROL23, 0b00000000); // vroi=0

    // register 46: DAC CONTROL 24
        res |= es_write_reg(dev, ES8388_DACCONTROL24, 0b00100001); // Set L1 R1 L2 R2 volume. 0x00: -30dB, 0x1E: 0dB, 0x21: 4.5dB

    // register 47: DAC CONTROL 25
        res |= es_write_reg(dev, ES8388_DACCONTROL25, 0b00100001);

    // register 48: DAC CONTROL 26
        res |= es_write_reg(dev, ES8388_DACCONTROL26, 0b00100001);

    // register 49: DAC CONTROL 27
        res |= es_write_reg(dev, ES8388_DACCONTROL27, 0b00100001);



    // =======================================================================================
    // =======================================================================================

    // Disable the internal DLL to improve 8K sample rate
    res |= es_write_reg(dev, 0x37, 0b11010000);
    res |= es_write_reg(dev, 0x39, 0b11010000);


    // se activa al final para evitar ruidos en el altavoz durante la configuracion
    res |= es8388_set_adc_dac_volume(dev, ES_MODULE_ADC, 100.0); // 100%

    

    //es8388_set_analog_pass_through(dev, 1);

    return res;
}

// This function sets the I2S format which can be one of
//		I2S_NORMAL
//		I2S_LEFT		Left Justified
//		I2S_RIGHT,      Right Justified
//		I2S_DSP,        dsp/pcm format
//
// and the bits per sample which must be one of
//		BIT_LENGTH_16BITS
//		BIT_LENGTH_18BITS
//		BIT_LENGTH_20BITS
//		BIT_LENGTH_24BITS
//		BIT_LENGTH_32BITS
//
// Note the above must match the ESP-IDF I2S configuration which is set separately
esp_err_t es8388_config_i2s(i2c_dev_t *dev, es_bits_length_t bits_length, es_module_t mode, es_format_t fmt)
{
    esp_err_t res = ESP_OK;
    uint8_t reg = 0;

    // Set the Format
    if (mode == ES_MODULE_ADC || mode == ES_MODULE_ADC_DAC)
    {
        ESP_LOGI(TAG, "Setting I2S ADC Format.");
        res = es_read_reg(dev, ES8388_ADCCONTROL4, &reg);
        reg = reg & 0xfc;
        res |= es_write_reg(dev, ES8388_ADCCONTROL4, reg | fmt);
    }
    if (mode == ES_MODULE_DAC || mode == ES_MODULE_ADC_DAC)
    {
        ESP_LOGI(TAG, "Setting I2S DAC Format.");
        res = es_read_reg(dev, ES8388_DACCONTROL1, &reg);
        reg = reg & 0xf9;
        res |= es_write_reg(dev, ES8388_DACCONTROL1, reg | (fmt << 1));
    }

    // Set the Sample bits length
    int bits = (int)bits_length;
    if (mode == ES_MODULE_ADC || mode == ES_MODULE_ADC_DAC)
    {
        ESP_LOGI(TAG, "Setting I2S ADC Bits: %d.", bits);
        res = es_read_reg(dev, ES8388_ADCCONTROL4, &reg);
        reg = reg & 0xe3;
        res |= es_write_reg(dev, ES8388_ADCCONTROL4, reg | (bits << 2));
    }
    if (mode == ES_MODULE_DAC || mode == ES_MODULE_ADC_DAC)
    {
        ESP_LOGI(TAG, "Setting I2S DAC Bits: %d.", bits);
        res = es_read_reg(dev, ES8388_DACCONTROL1, &reg);
        reg = reg & 0xc7;
        res |= es_write_reg(dev, ES8388_DACCONTROL1, reg | (bits << 3));
    }
    return res;
}

esp_err_t es8388_set_voice_mute(i2c_dev_t *dev, bool enable)
{
    esp_err_t res = ESP_OK;
    uint8_t reg = 0;
    res = es_read_reg(dev, ES8388_DACCONTROL3, &reg);
    reg = reg & 0xFB; // 1111 1011
    res |= es_write_reg(dev, ES8388_DACCONTROL3, reg | (((int)enable) << 2));
    return res;
}

// esp_err_t es8388_start(i2c_dev_t *dev, es_module_t mode) {
//     esp_err_t res = ESP_OK;
//     uint8_t prev_data = 0, data = 0;
//     es_read_reg(dev, ES8388_DACCONTROL21, &prev_data);
//     if (mode == ES_MODULE_LINE) {
//         res |= es_write_reg(dev, ES8388_DACCONTROL16, 0x09); // 0x00 audio on LIN1&RIN1,  0x09 LIN2&RIN2 by pass enable
//         res |= es_write_reg(dev, ES8388_DACCONTROL17, 0x50); // left DAC to left mixer enable  and  LIN signal to left mixer enable 0db  : bupass enable
//         res |= es_write_reg(dev, ES8388_DACCONTROL20, 0x50); // right DAC to right mixer enable  and  LIN signal to right mixer enable 0db : bupass enable
//         res |= es_write_reg(dev, ES8388_DACCONTROL21, 0xC0); //enable adc
//     } else {
//         res |= es_write_reg(dev, ES8388_DACCONTROL21, 0x80);   //enable dac
//     }
//     es_read_reg(dev, ES8388_DACCONTROL21, &data);
//     if (prev_data != data) {
//     	ESP_LOGI(TAG, "Resetting State Machine.");

//         res |= es_write_reg(dev, ES8388_CHIPPOWER, 0xF0);   //stop state machine
//         // res |= es_write_reg(dev, ES8388_CONTROL1, 0x16);
//         // res |= es_write_reg(dev, ES8388_CONTROL2, 0x50);
//         res |= es_write_reg(dev, ES8388_CHIPPOWER, 0x00);   //start state machine
//     }
//     if (mode == ES_MODULE_ADC || mode == ES_MODULE_ADC_DAC || mode == ES_MODULE_LINE) {
//     	ESP_LOGI(TAG, "Powering up ADC.");
//         res |= es_write_reg(dev, ES8388_ADCPOWER, 0x00);   //power up adc and line in
//     }
//     if (mode == ES_MODULE_DAC || mode == ES_MODULE_ADC_DAC || mode == ES_MODULE_LINE) {
//     	ESP_LOGI(TAG, "Powering up DAC.");
//         res |= es_write_reg(dev, ES8388_DACPOWER, 0x3c);   //power up dac and line out
//         //res |= es8388_set_voice_mute(dev, false);
//         ESP_LOGI(TAG, "es8388_start default is mode:%d", mode);
//     }

//     return res;
// }

// esp_err_t es8388_set_voice_volume(i2c_dev_t *dev, int volume) {
//     esp_err_t res = ESP_OK;
//     if (volume < 0)
//         volume = 0;
//     else if (volume > 100)
//         volume = 100;
//     volume /= 3;
//     res = es_write_reg(dev, ES8388_DACCONTROL24, volume);
//     res |= es_write_reg(dev, ES8388_DACCONTROL25, volume);
//     res |= es_write_reg(dev, ES8388_DACCONTROL26, volume);
//     res |= es_write_reg(dev, ES8388_DACCONTROL27, volume);
//     return res;
// }

void es8388_config(i2c_dev_t *dev)
{
    // Input/Output Modes
    //
    //	es_dac_output_t output = DAC_OUTPUT_LOUT1 | DAC_OUTPUT_LOUT2 | DAC_OUTPUT_ROUT1 | DAC_OUTPUT_ROUT2;
    //	es_adc_input_t input = ADC_INPUT_LINPUT1_RINPUT1;
    // 	es_adc_input_t input = ADC_INPUT_LINPUT2_RINPUT2;

    es_dac_output_t output = DAC_OUTPUT_LOUT1 | DAC_OUTPUT_LOUT2 | DAC_OUTPUT_ROUT1 | DAC_OUTPUT_ROUT2;
    // es_dac_output_t output = DAC_OUTPUT_LOUT1  | DAC_OUTPUT_ROUT1;
    // es_dac_output_t output = DAC_OUTPUT_LOUT2  | DAC_OUTPUT_ROUT2;

    // es_dac_output_t output = 0;
    es_adc_input_t input = ADC_INPUT_LINPUT2_RINPUT2;

    es8388_init(dev, output, input);

    // Modes Available
    //
    //	es_mode_t  = ES_MODULE_ADC;
    //	es_mode_t  = ES_MODULE_LINE;
    //	es_mode_t  = ES_MODULE_DAC;
    //	es_mode_t  = ES_MODULE_ADC_DAC;

    es_bits_length_t bits_length = BIT_LENGTH_16BITS;
    es_module_t module = ES_MODULE_ADC_DAC;
    es_format_t fmt = I2S_NORMAL;

    es8388_config_i2s(dev, bits_length, module, fmt);
    //  es8388_start(dev, module);
    // es8388_read_all(dev);
}

esp_err_t es8388_init_desc(i2c_dev_t *dev, i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio)
{
    CHECK_ARG(dev);

    dev->dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev->dev_cfg.device_address = ES8388_ADDR;
    dev->dev_cfg.scl_speed_hz = I2C_FREQ_HZ;
    dev->bus_cfg.i2c_port = port;
    dev->bus_cfg.sda_io_num = sda_gpio;
    dev->bus_cfg.scl_io_num = scl_gpio;
    i2c_setup_device(dev);

    return i2c_dev_create_mutex(dev);
}

esp_err_t es8388_free_desc(i2c_dev_t *dev)
{
    CHECK_ARG(dev);

    return i2c_dev_delete_mutex(dev);
}