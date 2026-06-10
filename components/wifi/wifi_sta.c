//
//  wifi_sta.c
//  esp32-ota-https
//
//  Updating the firmware over the air.
//
//  This module is responsible for establishing and maintaining the
//  WIFI connection to the defined access point.
//
//  Created by Andreas Schweizer on 11.01.2017.
//  Copyright © 2017 Classy Code GmbH
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//

//#define LWIP_DEBUG

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include <stdbool.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "lwip/api.h"
#include "lwip/err.h"
#include "lwip/netdb.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "mdns.h"
#include "wifi_sta.h"

#define TAG "wifi_sta"

bool lyratv4_3 = true;

/* FreeRTOS event group to signal when we are connected*/
static EventGroupHandle_t s_wifi_event_group;

/* The event group allows multiple bits for each event, but we only care about one event 
 * - are we connected to the AP with an IP? */
const int WIFI_CONNECTED_BIT = BIT0;
const int WIFI_AP_BIT = BIT1;
static int s_retry_num = 0;

static int8_t status = 0;
#define AP_1 0
#define AP_2 1
#define AUTO_AP 2

static char text_ip[17];
static wifi_config_t wifi_config;
static esp_netif_ip_info_t  info;
static esp_netif_t *ap_netif = NULL;


void start_mdns_service() {
    // initialize mDNS service
    esp_err_t err = mdns_init();
    if (err) {
        printf("MDNS Init failed: %d\n", err);
        return;
    }
    printf("MDNS Init OK\n");

    // set hostname and instance name
    if(!lyratv4_3){
        mdns_hostname_set("plataformaA");
        mdns_instance_name_set("audioA instance");
    }else{
        mdns_hostname_set("plataformaB");
        mdns_instance_name_set("audioB instance");
    }

    
}

void add_mdns_services() {
    //add our services
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);           // servidor web
    mdns_service_add(NULL, "_telnet", "_tcp", 23, NULL, 0);         // servidor telnet para control
    mdns_service_add(NULL, "_audiostream", "_udp", 6000, NULL, 0);  // servidor recepcion stream audio

    //NOTE: services must be added before their properties can be set
    //use custom instance for the web server
    mdns_service_instance_name_set("_http", "_tcp", "Audio Web Server");
    mdns_service_instance_name_set("_telnet", "_tcp", "Audio Telnet Server");    
    mdns_service_instance_name_set("_audiostream", "_udp", "Audio Rx Stream");            
}


esp_err_t find_mdns_host(char *target_ip) {
    target_ip[0] = '\0';
    mdns_result_t *results = NULL;

    uint32_t timeout_ms = 3000;
    const char *proto = "_udp";
    const char *service_type = "_audiostream";
    const char *target_hostname = "plataformaB";
    if(lyratv4_3){
        target_hostname = "plataformaA";
    }
    const int port = 6000;

    // Consulta los servicios mDNS de acuerdo al tipo y protocolo
    esp_err_t err = mdns_query_ptr(service_type, proto, timeout_ms, 20, &results); // filtro por servicio y protocolo
    
    if (err != ESP_OK || results == NULL) {
        ESP_LOGW(TAG, "Error en la consulta mDNS o no se encontraron servicios.");
        return ESP_ERR_NOT_FOUND;
    }

    mdns_result_t *r = results;
    bool found = false;

    while (r != NULL) {
        if (r->hostname != NULL && strcmp(r->hostname, target_hostname) == 0 && r->port == port) { // filtro por hostname y puerto
            found = true;
            
            mdns_ip_addr_t *a = r->addr;
            while (a != NULL) {
                // filtro IPv4
                if (a->addr.type == ESP_IPADDR_TYPE_V4) {
                    //ESP_LOGI(TAG, "Peer encontrado: %s", r->hostname);
                    //ESP_LOGI(TAG, "IP: " IPSTR ", Puerto: %u", IP2STR(&a->addr.u_addr.ip4), r->port);
                    snprintf(target_ip, 16, IPSTR, IP2STR(&a->addr.u_addr.ip4));
                }
                a = a->next; // siguiente ip del host
            }
            break; // host encontrado, salgo del bucle
        }
        r = r->next; // siguiente servicio encontrado
    }

    if (!found) {
        //ESP_LOGI(TAG, "Servicios encontrados, pero ninguno coincide con el host '%s'", target_hostname);
        return ESP_ERR_NOT_FOUND;
    }

    // Liberamos la memoria de los resultados
    mdns_query_results_free(results);

    return ESP_OK;
}


/**
 * @brief Wifi AP Event Handler
 *        @note
 *        this function handle AP events
 *
 * @param 	arg
 * 			even_id	Event to handle
 * 			handled	pointer output a integer, true if handled, false if not
 * @return
 *          nothing
 */
static void event_handler(void* arg, esp_event_base_t event_base, 
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        switch (status) {
            case AP_1:
                if (s_retry_num < EXAMPLE_ESP_MAXIMUM_RETRY) {
                            esp_wifi_connect();
                            xEventGroupClearBits(s_wifi_event_group, WIFI_AP_BIT);
                            xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);            
                            s_retry_num++;
                            ESP_LOGI(TAG, "retry to connect to the AP1 %d",s_retry_num);
                    } else {
                        status=AP_2;
                        ESP_LOGI(TAG,"connect to the AP1 fail");
                        ESP_LOGI(TAG,"tryng to connect to the AP2");

                        memset(&wifi_config, 0, sizeof(wifi_config));
                        strcpy((char *) wifi_config.sta.ssid, WIFI_NETWORK_SSID2);
                        strcpy((char *) wifi_config.sta.password, WIFI_NETWORK_PASSWORD2);          
                        ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config) );
                        s_retry_num=0;
                        esp_wifi_connect();
                        xEventGroupClearBits(s_wifi_event_group, WIFI_AP_BIT);
                        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT); 
                    }
                break;
            case AP_2:                         
                if (s_retry_num < EXAMPLE_ESP_MAXIMUM_RETRY) {
                    esp_wifi_connect();
                    xEventGroupClearBits(s_wifi_event_group, WIFI_AP_BIT);
                    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);            
                    s_retry_num++;
                    ESP_LOGI(TAG, "retry to connect to the AP2 %d",s_retry_num);
                } else {                    
                ESP_LOGI(TAG,"connect to the AP2 fail");
                ESP_LOGI(TAG,"Starting ACCESS POINT ESP32.."); 
                ap_netif = esp_netif_create_default_wifi_ap();
                assert( ap_netif );   
                // stop DHCP server                        
                ESP_ERROR_CHECK(esp_netif_dhcps_stop(ap_netif));
                ESP_LOGI(TAG,"- DHCP server stopped");
                // assign a static IP to the network interface
                memset(&info, 0, sizeof(info));
                IP4_ADDR(&info.ip, 192, 168, 1, 1);
                IP4_ADDR(&info.gw, 192, 168, 1, 1);
                IP4_ADDR(&info.netmask, 255, 255, 255, 0);
                ESP_ERROR_CHECK(esp_netif_set_ip_info(ap_netif, &info));
                ESP_LOGI(TAG,"- TCP adapter configured with IP 192.168.1.1/24");
                //oled_text_at(0,4,"IP: 192.168.1.1");
                // start the DHCP server
                ESP_ERROR_CHECK(esp_netif_dhcps_start(ap_netif));
                ESP_LOGI(TAG,"- DHCP server started");
                ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
                ESP_LOGI(TAG,"- Wifi adapter configured in SoftAP mode");
                // configure the wifi connection and start the interface
                wifi_config_t ap_config = {
                    .ap = {
                        .ssid = CONFIG_AP_SSID,
                        .password = CONFIG_AP_PASSWORD,
                        .ssid_len = strlen(CONFIG_AP_SSID),
                        .channel = CONFIG_AP_CHANNEL,
                        .authmode = CONFIG_AP_AUTHMODE,
                        .ssid_hidden = CONFIG_AP_SSID_HIDDEN,
                        .max_connection = CONFIG_AP_MAX_CONNECTIONS,
                        .beacon_interval = CONFIG_AP_BEACON_INTERVAL,
                    },
                };

                ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
                ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
                strcpy(text_ip,"192.168.1.1");
                ESP_LOGI(TAG,"- Wifi network settings applied");
                xEventGroupSetBits(s_wifi_event_group, WIFI_AP_BIT);
                xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
                status=AUTO_AP;
                }
                break;
            case AUTO_AP:
                break;
            default:
                break;       
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:%s",
                 ip4addr_ntoa((const struct ip4_addr *)&event->ip_info.ip));
        sprintf(text_ip,"%16s",ip4addr_ntoa((const struct ip4_addr *)&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" join, AID=%d", MAC2STR(event->mac), event->aid);
        
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" leave, AID=%d", MAC2STR(event->mac), event->aid);
    } else ESP_LOGI(TAG, "Wifi event not manageaded %s,%d", (char *)event_base, (int) event_id);
}

void timerCallBack( TimerHandle_t xTimer )
{
    if (xEventGroupGetBits(s_wifi_event_group) & WIFI_CONNECTED_BIT) return;
    status=AP_1;
    s_retry_num = 0;
    esp_event_post_to(event_handler,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL,0,10);    
}

/**
 * @brief Initialize Wifi
 *        @note
 *        Call this function to start wifi
 *
 */
esp_err_t init_wifi(void) {
    TimerHandle_t tmr;
    esp_err_t ret;
    int id = 1;

    // Initialize NVS
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // NVS partition was truncated and needs to be erased
        // Retry nvs_flash_init
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "Set up WIFI network connection new.");

    s_wifi_event_group = xEventGroupCreate();
    ret=esp_netif_init();
    if (ret != ESP_OK) return ret;
    ret=esp_event_loop_create_default();
    if (ret != ESP_OK) return ret;
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ret=esp_wifi_init(&cfg);
    if (ret != ESP_OK) return ret;

    ret=esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL);
    if (ret != ESP_OK) return ret;
    ret=esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL);      
    if (ret != ESP_OK) return ret;

    memset(&wifi_config, 0, sizeof(wifi_config));
    strcpy((char *) wifi_config.sta.ssid, WIFI_NETWORK_SSID1);
    strcpy((char *) wifi_config.sta.password, WIFI_NETWORK_PASSWORD1);   
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;

    ret=esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (ret != ESP_OK) return ret;
    ret=esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) return ret;
    ret=esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config);
    if (ret != ESP_OK) return ret;
    ret=esp_wifi_start();
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "wifi_init_sta finished.");
    //ESP_LOGI(TAG, "connect to ap SSID:%s password:%s",
    //          WIFI_NETWORK_SSID1, WIFI_NETWORK_PASSWORD1); 

    // Set timeout
    tmr = xTimerCreate("Wifi-Timer", pdMS_TO_TICKS(20000U), pdFALSE, ( void * )id, &timerCallBack);
    if( xTimerStart(tmr, 10 ) != pdPASS ) {
        ESP_LOGE(TAG, "Wifi Timer start error");
        return ESP_FAIL;
    }
    esp_wifi_set_ps(WIFI_PS_NONE);
    wifi_wait_until_conected();    
    start_mdns_service();
    add_mdns_services();

    return ESP_OK;
}

/**
 * @brief Wifi connected status
 *        @note
 *        this function return connected status of wifi
 *
 * @return
 *     - 1 if STA is connected
 *     - 0 if STA is not connected
 */
bool wifi_sta_is_connected(void)
{
    return (xEventGroupGetBits(s_wifi_event_group) & WIFI_CONNECTED_BIT) ? true : false;
}

/**
 * @brief Wifi AP status
 *        @note
 *        this function return 1 if Wifi is AP
 *
 * @return
 *     - 1 if STA is AP
 *     - 0 if STA is not AP
 */
bool wifi_sta_is_AP(void)
{
    return (xEventGroupGetBits(s_wifi_event_group) & WIFI_AP_BIT) ? true : false;
}

/**
 * @brief Block on wifi not connected
 *        @note
 *        this function block caller util wifi was on service
 *
 */
void wifi_wait_until_conected(void){
	    // Wait to wifi be ready
        xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
}


/**
 * @brief Return string with IP address
 *        @note
 *        This function return IP address after connection
 *
 */
char * wifi_address(void) {
	    return (char *) &text_ip;
}