//
//  wifi_sta.h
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

#ifndef __WIFI_STA__
#define __WIFI_STA__ 1

#define CONFIG_AP_SSID 		"AP_ESP32"
#define CONFIG_AP_PASSWORD  "aaaaaaaa"
#define CONFIG_AP_SSID_HIDDEN 0
#define CONFIG_AP_AUTHMODE WIFI_AUTH_WPA2_PSK
#define CONFIG_AP_CHANNEL 9
#define CONFIG_AP_MAX_CONNECTIONS 5
#define CONFIG_AP_BEACON_INTERVAL 100
#define EXAMPLE_ESP_MAXIMUM_RETRY 2

// Provide the network name and password of your WIFI network.
#define WIFI_NETWORK_SSID1      "aaaaaaaa"
#define WIFI_NETWORK_PASSWORD1  "aaaaaaaa"

#define WIFI_NETWORK_SSID2      "aaaaaaaa"
#define WIFI_NETWORK_PASSWORD2  "aaaaaaaa"



esp_err_t find_mdns_host(char *target_ip);

/**
 * @brief Wifi Init
 *
 * @param no parameters
 *
 * @return
 *     - ESP_OK Success
 *     - ESP_FAIL Error
 */
esp_err_t init_wifi(void);

/**
 * @brief Return if the device is conected to wifi network
 *
 * @param no parameters
 *
 * @return
 *     - True The device is currently connected to a network
 *     - False The device is not connected
 */
// Returns 1 if the device is currently connected to the specified network, 0 otherwise.
bool wifi_sta_is_connected(void);

/**
 * @brief Return if the device is AP or STA
 *
 * @param no parameters
 *
 * @return
 *     - True The device is currently an AP
 *     - False The device is currently an STA
 */
bool wifi_sta_is_AP(void);

/**
 * @brief Wait until the device is connected to the specified network
 *
 * @param no parameters
 *
 * @return
 *     - no return
 */
void wifi_wait_until_conected(void);

/**
 * @brief Return string with IP address
 *
 * @param no parameters
 *
 * @return
 *     - pointer string with IP address, only valid after connection
 */
char * wifi_address(void);

#endif // __WIFI_STA__
