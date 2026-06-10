/*
 * sd_logging.c
 *
 *  Created on: 15 de dic. de 2017
 *      Author: Manuel Sanchez Raya
 */

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/time.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include <errno.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"

#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "ntp_time.h"
#include "driver/sdmmc_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "logger.h"
#include "wifi_sta.h"
#include "esp_nspiffs.h"

#define TAG "sd_log"

#define FILE_MAX 80
#define SIZE_LINE 256

#define ARRAY_SIZE_OFFSET   6   //Increase this if print_real_time_stats returns ESP_ERR_INVALID_SIZE

const char *err_mem = "Cannot allocate storage.\n";

esp_err_t init_card(char *);
esp_err_t open_logfile(char *);

static bool LogCreated=false,SDCard_mounted=false,spiffs;
static SemaphoreHandle_t xSem_Log = NULL;

// info fixed strings
static char size_str[100];
static char logfile[FILE_MAX];
static char base_path[10];

esp_err_t init_spiffs(char *base_path) {
    ESP_LOGI(TAG, "Initializing SPIFFS");

    esp_vfs_spiffs_conf_t conf = {
      .base_path = "/spiffs",
      .partition_label = NULL,
      .max_files = 3,
      .format_if_mount_failed = true
    };
    strcpy(base_path,"/spiffs");
    // Use settings defined above to initialize and mount SPIFFS filesystem.
    // Note: esp_vfs_spiffs_register is an all-in-one convenience function.
    esp_err_t ret = esp_vfs_nspiffs_register(&conf);

    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount or format filesystem (%d) %s\n", errno, strerror(errno));
        } else if (ret == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "Failed to find SPIFFS partition (%d) %s\n", errno, strerror(errno));
        } else {
            ESP_LOGE(TAG, "Failed to initialize SPIFFS (%d) %s\n", errno, strerror(errno));
        }
        return ret;
    }
    
    size_t total = 0, used = 0;
    ret = esp_spiffs_info(conf.partition_label, &total, &used);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get SPIFFS partition information (%d) %s\n", errno, strerror(errno));
    } else {
        ESP_LOGI(TAG, "Partition size: total: %d, used: %d", total, used);
        if (false) {
            ESP_LOGI(TAG, "Formating SPIFFS partition...");
            ret = esp_spiffs_format(conf.partition_label);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to format filesystem");
                return ret;
            }           
        }
    }
    if (false) {
        ESP_LOGI(TAG, "Formating SPIFFS partition...");
        ret = esp_spiffs_format(conf.partition_label);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to format filesystem");
            return ret;
        }           
    }
    spiffs = true;
    return ESP_OK;
}

esp_err_t init_card(char *base_path){
    sdmmc_card_t *card;
    char *size, *size_free;
    FATFS *fs;
    DWORD fre_clust, fre_sect, tot_sect;

	ESP_LOGI(TAG, "Initializing SD card.");

    size = (char *) GET_MEM(50U);
    if (!size) {
        ESP_LOGE(TAG, "%s",err_mem);
        return ESP_ERR_NO_MEM;
    }

    size_free = (char *) GET_MEM(50U);
    if (!size_free) {
        ESP_LOGE(TAG, "%s",err_mem);
        return ESP_ERR_NO_MEM;
    }

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = 5000;
    // To use 1-line SD mode, uncomment the following line:
    host.flags = SDMMC_HOST_FLAG_1BIT;

    gpio_set_pull_mode(15, GPIO_PULLUP_ONLY);   // CMD, needed in 4- and 1- line modes
    gpio_set_pull_mode(2, GPIO_PULLUP_ONLY);    // D0, needed in 4- and 1-line modes
    gpio_set_pull_mode(4, GPIO_PULLUP_ONLY);    // D1, needed in 4-line mode only
    gpio_set_pull_mode(12, GPIO_PULLUP_ONLY);   // D2, needed in 4-line mode only
    gpio_set_pull_mode(13, GPIO_PULLUP_ONLY);   // D3, needed in 4- and 1-line modes 

    // gpio_pulldown_dis(13);
    // gpio_pullup_en(13);

    esp_vfs_fat_sdmmc_mount_config_t  mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024        
    }; 

    // Create the semaphore to guard a shared resource.
 	vSemaphoreCreateBinary( xSem_Log );
    // Use settings defined above to initialize SD card and mount FAT filesystem.
     // Note: esp_vfs_fat_sdmmc_mount is an all-in-one convenience function.
     // Please check its source code and implement error recovery when developing
     // production applications.

    sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
    esp_err_t ret = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot_config, &mount_config, &card);

     if (ret != ESP_OK) {
         if (ret == ESP_FAIL) {
        	 ESP_LOGE(TAG, "Failed to mount filesystem. Is formatted? (%d) %s\n", errno, strerror(errno));
         } else {
        	 ESP_LOGE(TAG, "Failed to initialize the card. "
                 "Make sure SD card lines have pull-up resistors in place. (%d) %s\n", errno, strerror(errno));
         }
         ret=init_spiffs(base_path);
         if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initalize internal filesystem(%d) %s\n", errno, strerror(errno));
         } else {
            SDCard_mounted=true;
            free(size);
            free(size_free);
            return ESP_OK;            
         }
        free(size);
        free(size_free);         
        return ret;
     }
     // Card has been initialized, print its properties
    sdmmc_card_print_info(stdout, card);

    /* Get volume information and free clusters of sdcard */
    f_getfree("/sdcard/", &fre_clust, &fs);
    /* Get total sectors and free sectors */
    tot_sect = (fs->n_fatent - 2) * fs->csize;
    fre_sect = fre_clust * fs->csize;
    uint64_t tmp_total_bytes = (uint64_t)tot_sect * FF_SS_SDCARD;
    uint64_t tmp_free_bytes = (uint64_t)fre_sect * FF_SS_SDCARD;

    /* Print the free space in bytes */
    if (tmp_total_bytes < 1024UL) sprintf(size,"%8d", (int)tmp_total_bytes);
    else if (tmp_total_bytes < (1024UL*1024)) sprintf(size,"%6dKB", (int)(tmp_total_bytes / 1024UL));
    else if (tmp_total_bytes < (1024UL*1024*1024)) sprintf(size,"%6dMB", (int)(tmp_total_bytes / (1024UL * 1024)));
    else sprintf(size,"%6d.%2dGB", (int)(tmp_total_bytes / (1024UL * 1024 * 1024)),((int)(tmp_total_bytes / (1024UL * 1024))%1024)/10);
    
    if (tmp_free_bytes < 1024UL) sprintf(size_free,"%8d", (int)tmp_free_bytes);
    else if (tmp_free_bytes < (1024UL*1024)) sprintf(size_free,"%6dKB", (int)(tmp_free_bytes / 1024UL));
    else if (tmp_free_bytes < (1024UL*1024*1024)) sprintf(size_free,"%6dMB", (int)(tmp_free_bytes / (1024UL * 1024)));
    else sprintf(size_free,"%6d.%2dGB", (int)(tmp_free_bytes / (1024UL * 1024 * 1024)),((int)(tmp_free_bytes / (1024UL * 1024))%1024)/10);

    sprintf(size_str,"SDCARD: %s total bytes. %s free bytes.\n\r", size, size_free);    

    strcpy(base_path,"/sdcard");
    SDCard_mounted=true;
    spiffs = false;
    free(size);
    free(size_free);    
    return ESP_OK;
}

esp_err_t logger_format_spiffs(void) {
    esp_err_t ret;

    if (!spiffs) return ESP_FAIL;
    ret = esp_vfs_spiffs_unregister(NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to unregister SPIFFS.");
        return ESP_FAIL;
    }  
    ESP_LOGI(TAG, "Formating SPIFFS partition...");
    ret = esp_spiffs_format(NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to format filesystem.");
        return ESP_FAIL;
    }  
    init_spiffs(base_path);
    open_logfile(base_path);

    return ESP_OK;
}

esp_err_t open_logfile(char *base_path) {
    FILE * log_file;
    char *date;
    struct stat st;
    int res;
    char tpath[15];


    date = (char *) GET_MEM(128U);
    if (!date) {
        ESP_LOGE(TAG, "%s",err_mem);
        return ESP_ERR_NO_MEM;
    }

    if (!SDCard_mounted) return ESP_FAIL;

    strcpy(tpath,base_path);
    strcat(tpath,"/web");

    if (stat(tpath, &st) == -1) {
        res = mkdir(tpath, 0777);
        if (res != 0) {
            ESP_LOGE(TAG, "  Error creating directory %s (%d) %s\n", tpath, errno, strerror(errno));
        }
    } 

    strcpy(tpath,base_path);
    strcat(tpath,"/data");

    if (stat(tpath, &st) == -1) {
        res = mkdir(tpath, 0777);
        if (res != 0) {
            ESP_LOGE(TAG, "  Error creating directory %s (%d) %s\n", tpath, errno, strerror(errno));
        }
    } 

    strcpy(tpath,base_path);
    strcat(tpath,"/log");

    if (stat(tpath, &st) == -1) {
        res = mkdir(tpath, 0777);
        if (res != 0) {
            ESP_LOGE(TAG, "  Error creating directory (%d) %s\n", errno, strerror(errno));
        }
    } 

    //escribimos el fichero
    time_t t = time(NULL);
    struct tm tm = *localtime(&t);    
	utc_to_tz(&tm);
    uint16_t year = ((tm.tm_year + 1900)-2000)%100;
    sprintf(date,"%02d%02d%02d", tm.tm_mday, tm.tm_mon + 1, year);
    sprintf(logfile,"%s/%s.txt",tpath,date);
    sprintf(date,"[%02d/%02d/%02d:%02d:%02d:%02d] ", tm.tm_mday, tm.tm_mon + 1, year, tm.tm_hour, tm.tm_min, tm.tm_sec);
    strcat(date,"ESP32 Init logging.");
    ESP_LOGI(TAG, "%s",date);
    strcat(date,"\x0D\x0A");

    if (stat(logfile,&st)!=0) {
    	ESP_LOGI(TAG, "Creating file log: %s.\n",logfile);
        xSemaphoreTake( xSem_Log, portMAX_DELAY );
    	if ((log_file = fopen(logfile, "a"))) {
    		fwrite(date,1,strlen(date),log_file);
    		fclose(log_file);
    	} else ESP_LOGE(TAG, "Error creating log file.(%d) %s\n", errno, strerror(errno));
        xSemaphoreGive( xSem_Log );
    }
    free(date);
	LogCreated=true;
    return ESP_OK;
}

bool Storage_active(void) {
    return (SDCard_mounted && LogCreated);
}

bool SPIFFS_partition(void) {
    return spiffs;
}

int8_t utc_to_tz(struct tm *time) {

	bool dst = false;
	int8_t tzom = 0;
 
	// apply base timezone offset
//	time->tm_hour += 1; // e.g. central europe
	time->tm_min += tzom;
	time->tm_hour += 1;

	// call mktime to fix up (needed if applying offset has rolled the date back/forward a day)
	// also sets yday and fixes wday (if it was wrong from the rtc)
	mktime(time);

	// work out if we should apply dst, modify according to your local rules
    if (time->tm_mon < 2 || time->tm_mon > 9) {
		// these months are completely out of DST
	} else if (time->tm_mon > 2 && time->tm_mon < 9) {
		// these months are completely in DST
		dst = true;
	} else {
		// else we must be in one of the change months
		// work out when the last sunday was (could be today)
		int previousSunday = time->tm_mday - time->tm_wday;
		if (time->tm_mon == 2) { // march
			// was last sunday (which could be today) the last sunday in march
			if (previousSunday >= 25) {
				// are we actually on the last sunday today
				if (time->tm_wday == 0) {
					// if so are we at/past 2am gmt
					int s = (time->tm_hour * 3600) + (time->tm_min * 60) + time->tm_sec;
					if (s >= 7200) dst = true;
				} else {
					dst = true;
				}
			}
		} else if (time->tm_mon == 9) {
			// was last sunday (which could be today) the last sunday in october
			if (previousSunday >= 25) {
				// we have reached/passed it, so is it today?
				if (time->tm_wday == 0) {
					// change day, so are we before 1am gmt (2am localtime)
					int s = (time->tm_hour * 3600) + (time->tm_min * 60) + time->tm_sec;
					if (s < 3600) dst = true;
				}
			} else {
				// not reached the last sunday yet
				dst = true;
			}
		}
	}

	if (dst) {
		// add the dst hour
		time->tm_hour += 1;
		// mktime will fix up the time/date if adding an hour has taken us to the next day
		mktime(time);
		// don't rely on isdst returned by mktime, it doesn't know about timezones and tends to reset this to 0
		time->tm_isdst = 1;
	} else {
		time->tm_isdst = 0;
	}
	return -1;
}

int8_t  tz_to_utc(struct tm *time) {

	bool dst = false;
	int8_t tzom = 0;
 
	// apply base timezone offset
//	time->tm_hour += 1; // e.g. central europe
	time->tm_min += tzom;
	time->tm_hour += -1;

	// call mktime to fix up (needed if applying offset has rolled the date back/forward a day)
	// also sets yday and fixes wday (if it was wrong from the rtc)
	mktime(time);

	// work out if we should apply dst, modify according to your local rules
    if (time->tm_mon < 2 || time->tm_mon > 9) {
		// these months are completely out of DST
	} else if (time->tm_mon > 2 && time->tm_mon < 9) {
		// these months are completely in DST
		dst = true;
	} else {
		// else we must be in one of the change months
		// work out when the last sunday was (could be today)
		int previousSunday = time->tm_mday - time->tm_wday;
		if (time->tm_mon == 2) { // march
			// was last sunday (which could be today) the last sunday in march
			if (previousSunday >= 25) {
				// are we actually on the last sunday today
				if (time->tm_wday == 0) {
					// if so are we at/past 2am gmt
					int s = (time->tm_hour * 3600) + (time->tm_min * 60) + time->tm_sec;
					if (s >= 7200) dst = true;
				} else {
					dst = true;
				}
			}
		} else if (time->tm_mon == 9) {
			// was last sunday (which could be today) the last sunday in october
			if (previousSunday >= 25) {
				// we have reached/passed it, so is it today?
				if (time->tm_wday == 0) {
					// change day, so are we before 1am gmt (2am localtime)
					int s = (time->tm_hour * 3600) + (time->tm_min * 60) + time->tm_sec;
					if (s < 3600) dst = true;
				}
			} else {
				// not reached the last sunday yet
				dst = true;
			}
		}
	}

	if (dst) {
		// add the dst hour
		time->tm_hour -= 1;
		// mktime will fix up the time/date if adding an hour has taken us to the next day
		mktime(time);
		// don't rely on isdst returned by mktime, it doesn't know about timezones and tends to reset this to 0
		time->tm_isdst = 1;
	} else {
		time->tm_isdst = 0;
	}
	return -1;
}

esp_err_t ESP_LOGC(const char* dbg_lvl, char *fmt, ...)
{
    FILE *log_file;
    va_list argptr;
    size_t f_size;
    char *formatted_string;

    time_t t = time(NULL);
    struct tm tm = *localtime(&t);
	utc_to_tz(&tm);

    formatted_string = (char *) GET_MEM(SIZE_LINE);
    if (!formatted_string) {
        ESP_LOGE(TAG, "%s",err_mem);
        return ESP_ERR_NO_MEM;
    }

    sprintf(formatted_string,"[%s:%02d/%02d/%02d:%02d:%02d:%02d] ", dbg_lvl, tm.tm_mday, tm.tm_mon + 1, (tm.tm_year + 1900)-2000, tm.tm_hour, tm.tm_min, tm.tm_sec);
    f_size = strlen(formatted_string);

    va_start(argptr,fmt);
    vsnprintf(formatted_string+f_size, SIZE_LINE-f_size, fmt, argptr);
    va_end(argptr);
    puts(formatted_string);

    if (!(SDCard_mounted && LogCreated)) {
        return ESP_FAIL;
    }
    strcat(formatted_string,"\x0D\x0A");
    xSemaphoreTake( xSem_Log, portMAX_DELAY );
    if((log_file = fopen(logfile, "a"))) {
        fwrite(formatted_string,1,strlen(formatted_string),log_file);
    } else {
        ESP_LOGE(TAG, "Cannot write in storage.(%d) %s\n", errno, strerror(errno));
        free(formatted_string);
        xSemaphoreGive( xSem_Log );
        return ESP_FAIL;
    }
    fclose(log_file);
    free(formatted_string);
    xSemaphoreGive( xSem_Log );

    return ESP_OK;
}

char *get_basepath(void) {
    return (char *) &base_path;
}

char *get_logfile(void) {
    return (char *) &logfile;
}

char *get_sizefat(void) {
    return (char *) &size_str;
}

void hex_dump(char *legend, uint8_t *buffer2, int len) {
	char *buffer,*ascii,*cad;
	int k,i,j;

    buffer = (char *) GET_MEM(90U);
    if (!buffer) {
        ESP_LOGE(TAG, "%s",err_mem);
        return;
    }

    ascii = (char *) GET_MEM(20U);
    if (!ascii) {
        ESP_LOGE(TAG, "%s",err_mem);
        return;
    }

    cad = (char *) GET_MEM(20U);
    if (!cad) {
        ESP_LOGE(TAG, "%s",err_mem);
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
            ascii[16] = '\0';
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
}


esp_err_t logger_init(bool update_time, i2c_port_t port, gpio_num_t sda_gpio, gpio_num_t scl_gpio){
	esp_err_t result;

    result=init_time(update_time, port,sda_gpio,scl_gpio);
    if (result != ESP_OK) return result;

	result=init_card(base_path);
	if (result != ESP_OK) return result;

	result=open_logfile(base_path);
	if (result != ESP_OK) return result;

	return ESP_OK;
}

/**
 * @brief   Function to print the CPU usage of tasks over a given duration.
 *
 * This function will measure and print the CPU usage of tasks over a specified
 * number of ticks (i.e. real time stats). This is implemented by simply calling
 * uxTaskGetSystemState() twice separated by a delay, then calculating the
 * differences of task run times before and after the delay.
 *
 * @note    If any tasks are added or removed during the delay, the stats of
 *          those tasks will not be printed.
 * @note    This function should be called from a high priority task to minimize
 *          inaccuracies with delays.
 * @note    When running in dual core mode, each core will correspond to 50% of
 *          the run time.
 *
 * @param   xTicksToWait    Period of stats measurement
 *
 * @return
 *  - ESP_OK                Success
 *  - ESP_ERR_NO_MEM        Insufficient memory to allocated internal arrays
 *  - ESP_ERR_INVALID_SIZE  Insufficient array size for uxTaskGetSystemState. Trying increasing ARRAY_SIZE_OFFSET
 *  - ESP_ERR_INVALID_STATE Delay duration too short
 */
esp_err_t print_real_time_stats(int xTicksToWait, esp_err_t (*print)(char *))
{
    TaskStatus_t *start_array = NULL, *end_array = NULL;
    UBaseType_t start_array_size, end_array_size;
    uint32_t start_run_time, end_run_time;
    char *cadena = NULL;
    esp_err_t ret;

    //Allocate array to store current task states
    start_array_size = uxTaskGetNumberOfTasks() + ARRAY_SIZE_OFFSET;

    start_array = (TaskStatus_t *) GET_MEM(sizeof(TaskStatus_t) * start_array_size);
    if (!start_array) {
        ret = ESP_ERR_NO_MEM;
        goto exit;        
    }

    //Get current task states
    UBaseType_t tmp = uxTaskGetSystemState(start_array, start_array_size, &start_run_time);
    if (tmp == 0) {
        print("ESP_ERR_INVALID_SIZE\r\n");
        ret = ESP_ERR_INVALID_SIZE;
        free(start_array);
        goto exit;
    }
    start_array_size = tmp;

    cadena = (char *) GET_MEM(256U);
    if (!cadena) {
        ret = ESP_ERR_NO_MEM;
        free(start_array);
        goto exit;        
    }
    vTaskDelay(pdMS_TO_TICKS(xTicksToWait));

    //Allocate array to store tasks states post delay
    end_array_size = uxTaskGetNumberOfTasks() + ARRAY_SIZE_OFFSET;

    end_array = (TaskStatus_t *) GET_MEM(sizeof(TaskStatus_t) * end_array_size);
    if (!end_array) {
        ret = ESP_ERR_NO_MEM;
        free(start_array);
        free(cadena);        
        goto exit;
    }
    //Get post delay task states
    end_array_size = uxTaskGetSystemState(end_array, end_array_size, &end_run_time);
    if (end_array_size == 0) {
        print("ESP_ERR_INVALID_SIZE\r\n");
        ret = ESP_ERR_INVALID_SIZE;
        free(start_array);
        free(end_array);
        free(cadena);                
        goto exit;
    }

    //Calculate total_elapsed_time in units of run time stats clock period.
    uint32_t total_elapsed_time = (end_run_time - start_run_time);
    if (total_elapsed_time == 0) {
        ret = ESP_ERR_INVALID_STATE;
        free(start_array);
        free(end_array);
        free(cadena);                        
        goto exit;
    }

    print("|         Task      | Run Time | Percentage\n\r");
    //Match each task in start_array to those in the end_array
    for (int i = 0; i < start_array_size; i++) {
        int k = -1;
        for (int j = 0; j < end_array_size; j++) {
            if (start_array[i].xHandle == end_array[j].xHandle) {
                k = j;
                //Mark that task have been matched by overwriting their handles
                start_array[i].xHandle = NULL;
                end_array[j].xHandle = NULL;
                break;
            }
        }
        //Check if matching task found
        if (k >= 0) {
            uint32_t task_elapsed_time = end_array[k].ulRunTimeCounter - start_array[i].ulRunTimeCounter;
            float percentage_time = ((float)(task_elapsed_time * 100UL)) / (total_elapsed_time * portNUM_PROCESSORS);
            sprintf(cadena,"|  %15s  |  %06ld  | %.2f%%\n\r", start_array[i].pcTaskName, task_elapsed_time, percentage_time);
            print(cadena);
        }
    }

    //Print unmatched tasks
    for (int i = 0; i < start_array_size; i++) {
        if (start_array[i].xHandle != NULL) {
            sprintf(cadena,"|  %s  | Deleted\n\r", start_array[i].pcTaskName);
            print(cadena);
        }
    }
    for (int i = 0; i < end_array_size; i++) {
        if (end_array[i].xHandle != NULL) {
            sprintf(cadena,"|  %s  | Created\n\r", end_array[i].pcTaskName);
            print(cadena);
        }
    }
    ret = ESP_OK;
    free(start_array);
    free(end_array);
    free(cadena);  
exit:    //Common return path
    return ret;
}

void str_lower(char *cad) {
    int i;
    for (i=0; *cad && i<100; ++cad)
        *cad = tolower(*cad);    
}


