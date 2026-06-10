/**
 * @file pcf85263.c
 *
 * ESP-IDF driver for pcf85263 RTC and DS3231 high precision RTC module
 *
 * Ported from esp-open-rtos
 *
 * Copyright (C) 2015 Richard A Burton <richardaburton@gmail.com>\n
 * Copyright (C) 2016 Bhuvanchandra DV <bhuvanchandra.dv@gmail.com>\n
 * Copyright (C) 2018 Ruslan V. Uss <unclerus@gmail.com>
 *
 * MIT Licensed as described in the file LICENSE
 */
#include <esp_err.h>
#include <string.h>
#include "pcf85263.h"

#define I2C_FREQ_HZ 400000

static uint8_t bcd2dec(uint8_t val)
{
    return (val >> 4) * 10 + (val & 0x0f);
}

static uint8_t dec2bcd(uint8_t val)
{
    return ((val / 10) << 4) + (val % 10);
}


/* static void hex_dump(char *legend, uint8_t *buffer2, int len) {
	char *buffer,*ascii,*cad;
	int k,i,j;

    buffer = (char *) malloc(90U);
    if (!buffer) {
        return;
    }

    ascii = (char *) malloc(20U);
    if (!ascii) {
        free(buffer);
        return;
    }

    cad = (char *) malloc(20U);
    if (!cad) {
        free(buffer);
        free(ascii);
        return;
    }


	k=0;	
    printf("%s.\n",legend);		
	while (len>0) {
		sprintf(cad,"%06X  |  ",k);
		strcpy(buffer,cad);		        					
		for (i = 0; i < ((len<16) ? len:16); ++i) {
			sprintf(cad,"%02X ", buffer2[i+k]);
			strcat(buffer,cad);			
			if (buffer2[i+k] >= ' ' && buffer2[i+k] <= '~') 
				ascii[i % 16] = buffer2[i+k];
			else
				ascii[i % 16] = '.';
		}
		strcat(buffer," ");
		if (len>=16U) {
			strcat(buffer,"|  ");
			strcat(buffer,ascii);
			strcat(buffer," \r\n");							
		} else {
			ascii[i % 16] = '\0';
			for (j = i; j < 16; ++j) {
				strcat(buffer,"   ");
			}
			strcat(buffer,"|  ");
			strcat(buffer,ascii);
			strcat(buffer," \r\n");		
		}						
		printf(buffer);
		len-=16;
        k+=16;
	}	
    free(buffer);
    free(ascii);
    free(cad);
} */

esp_err_t pcf85263_init_desc(i2c_dev_t *dev, i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio)
{
    CHECK_ARG(dev);

    dev->dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev->dev_cfg.device_address = PCF85263_I2C_ADDRESS;
    dev->dev_cfg.scl_speed_hz = 100000;
    dev->bus_cfg.i2c_port = port;
    dev->bus_cfg.sda_io_num = sda_gpio;
    dev->bus_cfg.scl_io_num = scl_gpio;
    i2c_setup_device(dev);
    return i2c_dev_create_mutex(dev);
}

esp_err_t pcf85263_free_desc(i2c_dev_t *dev)
{
    CHECK_ARG(dev);

    return i2c_dev_delete_mutex(dev);
}

esp_err_t pcf85263_set_time(i2c_dev_t *dev, struct tm *time)
{
    CHECK_ARG(dev && time);

    uint8_t data[10];

  //  hex_dump(time,sizeof(struct tm),"Time before adjust: ");

 //   unapplyTZ(time,-1);

//    hex_dump(time,sizeof(struct tm),"Time after adjust: ");

    /* time/date data */
    data[0] = 0x01;   
    data[1] = 0xA4;    
    data[2] = 0x00;
    data[3] = dec2bcd(time->tm_sec);
    data[4] = dec2bcd(time->tm_min);
    data[5] = dec2bcd(time->tm_hour);
    /* The week data must be in the range 1 to 7, and to keep the start on the
     * same day as for tm_wday have it start at 1 on Sunday. */
    data[6] = dec2bcd(time->tm_mday);
    data[7] = dec2bcd(time->tm_wday + 1);    
    data[8] = dec2bcd(time->tm_mon + 1);
    data[9] = dec2bcd(time->tm_year - 100);

   // hex_dump("Time writing RTC: ", data,sizeof(data));

    I2C_DEV_TAKE_MUTEX(dev);
    I2C_DEV_CHECK(dev, i2c_dev_write_reg(dev, PCF85263_CTL_STOP_ENABLE, data, sizeof(data)));
    uint8_t tmp = 0x00;
    I2C_DEV_CHECK(dev, i2c_dev_write_reg(dev, PCF85263_CTL_STOP_ENABLE, &tmp, 1));    
    I2C_DEV_GIVE_MUTEX(dev);

    return ESP_OK;
}

// esp_err_t pcf85263_set_alarm(i2c_dev_t *dev, ds3231_alarm_t alarms, struct tm *time1,
//         ds3231_alarm1_rate_t option1, struct tm *time2, ds3231_alarm2_rate_t option2)
// {
//     CHECK_ARG(dev);

//     int i = 0;
//     uint8_t data[7];

//     /* alarm 1 data */
//     if (alarms != DS3231_ALARM_2)
//     {
//         CHECK_ARG(time1);
//         data[i++] = (option1 >= DS3231_ALARM1_MATCH_SEC ? dec2bcd(time1->tm_sec) : DS3231_ALARM_NOTSET);
//         data[i++] = (option1 >= DS3231_ALARM1_MATCH_SECMIN ? dec2bcd(time1->tm_min) : DS3231_ALARM_NOTSET);
//         data[i++] = (option1 >= DS3231_ALARM1_MATCH_SECMINHOUR ? dec2bcd(time1->tm_hour) : DS3231_ALARM_NOTSET);
//         data[i++] = (option1 == DS3231_ALARM1_MATCH_SECMINHOURDAY ? (dec2bcd(time1->tm_wday + 1) & DS3231_ALARM_WDAY) :
//             (option1 == DS3231_ALARM1_MATCH_SECMINHOURDATE ? dec2bcd(time1->tm_mday) : DS3231_ALARM_NOTSET));
//     }

//     /* alarm 2 data */
//     if (alarms != DS3231_ALARM_1)
//     {
//         CHECK_ARG(time2);
//         data[i++] = (option2 >= DS3231_ALARM2_MATCH_MIN ? dec2bcd(time2->tm_min) : DS3231_ALARM_NOTSET);
//         data[i++] = (option2 >= DS3231_ALARM2_MATCH_MINHOUR ? dec2bcd(time2->tm_hour) : DS3231_ALARM_NOTSET);
//         data[i++] = (option2 == DS3231_ALARM2_MATCH_MINHOURDAY ? (dec2bcd(time2->tm_wday + 1) & DS3231_ALARM_WDAY) :
//             (option2 == DS3231_ALARM2_MATCH_MINHOURDATE ? dec2bcd(time2->tm_mday) : DS3231_ALARM_NOTSET));
//     }

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, i2c_dev_write_reg(dev, (alarms == DS3231_ALARM_2 ? DS3231_ADDR_ALARM2 : DS3231_ADDR_ALARM1), data, i));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

/* Get a byte containing just the requested bits
 * pass the register address to read, a mask to apply to the register and
 * an uint* for the output
 * you can test this value directly as true/false for specific bit mask
 * of use a mask of 0xff to just return the whole register byte
 * returns true to indicate success
 */
static esp_err_t pcf85263_get_flag(i2c_dev_t *dev, uint8_t addr, uint8_t mask, uint8_t *flag)
{
    uint8_t data;

    /* get register */
    esp_err_t res = i2c_dev_read_reg(dev, addr, &data, 1);
    if (res != ESP_OK)
        return res;

    /* return only requested flag */
    *flag = (data & mask);
    return ESP_OK;
}

/* Set/clear bits in a byte register, or replace the byte altogether
 * pass the register address to modify, a byte to replace the existing
 * value with or containing the bits to set/clear and one of
 * BIT_SET/BIT_CLEAR/BIT_REPLACE
 * returns true to indicate success
 */
static esp_err_t pcf85263_set_flag(i2c_dev_t *dev, uint8_t addr, uint8_t bits, uint8_t mode)
{
    uint8_t data;

    /* get status register */
    esp_err_t res = i2c_dev_read_reg(dev, addr, &data, 1);
    if (res != ESP_OK)
        return res;
    /* clear the flag */
    if (mode == BIT_REPLACE)
        data = bits;
    else if (mode == BIT_SET)
        data |= bits;
    else
        data &= ~bits;

    return i2c_dev_write_reg(dev, addr, &data, 1);
}

esp_err_t pcf85263_get_oscillator_stop_flag(i2c_dev_t *dev, bool *flag)
{
    CHECK_ARG(dev && flag);

    uint8_t f;

    I2C_DEV_TAKE_MUTEX(dev);
    I2C_DEV_CHECK(dev, pcf85263_get_flag(dev, PCF85263_RTC_SECONDS, PCF85263_RTC_SECONDS_OS, &f));
    I2C_DEV_GIVE_MUTEX(dev);

    *flag = (f ? true : false);

    return ESP_OK;
}

esp_err_t pcf85263_clear_oscillator_stop_flag(i2c_dev_t *dev)
{
    CHECK_ARG(dev);

    I2C_DEV_TAKE_MUTEX(dev);
    I2C_DEV_CHECK(dev, pcf85263_set_flag(dev, PCF85263_RTC_SECONDS, PCF85263_RTC_SECONDS_OS, BIT_CLEAR));
    I2C_DEV_GIVE_MUTEX(dev);

    return ESP_OK;
}

// esp_err_t ds3231_get_alarm_flags(i2c_dev_t *dev, ds3231_alarm_t *alarms)
// {
//     CHECK_ARG(dev && alarms);

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_get_flag(dev, DS3231_ADDR_STATUS, DS3231_ALARM_BOTH, (uint8_t *)alarms));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

// esp_err_t ds3231_clear_alarm_flags(i2c_dev_t *dev, ds3231_alarm_t alarms)
// {
//     CHECK_ARG(dev);

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_set_flag(dev, DS3231_ADDR_STATUS, alarms, DS3231_CLEAR));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

// esp_err_t ds3231_enable_alarm_ints(i2c_dev_t *dev, ds3231_alarm_t alarms)
// {
//     CHECK_ARG(dev);

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_set_flag(dev, DS3231_ADDR_CONTROL, DS3231_CTRL_ALARM_INTS | alarms, DS3231_SET));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

// esp_err_t ds3231_disable_alarm_ints(i2c_dev_t *dev, ds3231_alarm_t alarms)
// {
//     CHECK_ARG(dev);

//     /* Just disable specific alarm(s) requested
//      * does not disable alarm interrupts generally (which would enable the squarewave)
//      */
//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_set_flag(dev, DS3231_ADDR_CONTROL, alarms, DS3231_CLEAR));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

esp_err_t pcf85263_enable_32khz(i2c_dev_t *dev)
{
    CHECK_ARG(dev);

    I2C_DEV_TAKE_MUTEX(dev);
    uint8_t tmp = PCF85263_CTL_FUNC_COF_32KHZ;
    I2C_DEV_CHECK(dev, i2c_dev_write_reg(dev, PCF85263_CTL_FUNCTION, &tmp, 1));
    I2C_DEV_GIVE_MUTEX(dev);

    return ESP_OK;
}

esp_err_t pcf85263_disable_32khz(i2c_dev_t *dev)
{
    CHECK_ARG(dev);

    I2C_DEV_TAKE_MUTEX(dev);
    uint8_t tmp = PCF85263_CTL_FUNC_COF_LOW;
    I2C_DEV_CHECK(dev, i2c_dev_write_reg(dev, PCF85263_CTL_FUNCTION, &tmp, 1));
    I2C_DEV_GIVE_MUTEX(dev);

    return ESP_OK;
}

// esp_err_t pcf85263_enable_squarewave(i2c_dev_t *dev)
// {
//     CHECK_ARG(dev);

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_set_flag(dev, DS3231_ADDR_CONTROL, DS3231_CTRL_ALARM_INTS, DS3231_CLEAR));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

// esp_err_t ds3231_disable_squarewave(i2c_dev_t *dev)
// {
//     CHECK_ARG(dev);

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_set_flag(dev, DS3231_ADDR_CONTROL, DS3231_CTRL_ALARM_INTS, DS3231_SET));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

// esp_err_t ds3231_set_squarewave_freq(i2c_dev_t *dev, ds3231_sqwave_freq_t freq)
// {
//     CHECK_ARG(dev);

//     uint8_t flag = 0;

//     I2C_DEV_TAKE_MUTEX(dev);
//     I2C_DEV_CHECK(dev, ds3231_get_flag(dev, DS3231_ADDR_CONTROL, 0xff, &flag));
//     flag &= ~DS3231_SQWAVE_8192HZ;
//     flag |= freq;
//     I2C_DEV_CHECK(dev, ds3231_set_flag(dev, DS3231_ADDR_CONTROL, flag, DS3231_REPLACE));
//     I2C_DEV_GIVE_MUTEX(dev);

//     return ESP_OK;
// }

esp_err_t pcf85263_get_time(i2c_dev_t *dev, struct tm *time)
{
    CHECK_ARG(dev && time);

    uint8_t data[7];

    /* read time */
    I2C_DEV_TAKE_MUTEX(dev);
    I2C_DEV_CHECK(dev, i2c_dev_read_reg(dev, PCF85263_RTC_SECONDS, data, 7));
    I2C_DEV_GIVE_MUTEX(dev);

   // hex_dump("Time from RTC: ", data,sizeof(data));

    /* convert to unix time structure */
    time->tm_sec = bcd2dec(data[0]&0x7F);
    time->tm_min = bcd2dec(data[1]&0x7F);
    time->tm_hour = bcd2dec(data[2]); /* 24H */
    time->tm_mday = bcd2dec(data[3]);
    time->tm_wday = bcd2dec(data[4]) - 1;    
    time->tm_mon  = bcd2dec(data[5] & PCF85263_RTC_MONTHS_MASK) - 1;
    time->tm_year = bcd2dec(data[6]) + 100;
    time->tm_isdst = 1;

    return ESP_OK;
}
