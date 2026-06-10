#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_err.h"
//#include "sdkconfig.h"
#include <string.h>

#include "es8388.h"
#include "stflash.h"
#include "command.h"
#include "tcp_server.h"
#include "udp_server.h"
#include "udp_client.h"
#include "logger.h"
#include "audio_tx.h"
#include "control.h"
#include "audio.h"

#include "wifi_sta.h"

#include "audio_tx.h"
#include <lwip/inet.h>

#include "lwip/sockets.h"
#include "lwip/netdb.h"

#include "esp_timer.h"
#include "esp_rom_sys.h"

static const char *TAG = "audio_control";

main_config *local_config;

i2c_dev_t *es8388_dev = NULL;

static char textbuf[96];
bool tx_on = true;
bool rx_on = true;
char udp_ip_server[20];

// funciones de control para servidor telnet
esp_err_t control_daclevel(char *ibuf,esp_err_t (*print)(char *)) {
	int16_t level;

	if (ibuf) {
		level = atoi(ibuf);
		if (level<0) level = 0;
        if (level>100) level = 100;		
		sprintf(textbuf,"Setting dac_level: %d %%",level);
        es8388_set_adc_dac_volume(es8388_dev, ES_MODULE_DAC, (float)level);  
        //ramp_to(es8388_dev,(float)level);
        local_config->amplitude = level;
	} else {
		sprintf(textbuf,"Level: %d %%",local_config->amplitude);
	}
	print(textbuf);
	return ESP_OK;
}

esp_err_t control_adc_pga(char *ibuf,esp_err_t (*print)(char *)) {
	int16_t level;

	if (ibuf) {
		level = atoi(ibuf);
        if (level<0) level = 0;
		if (level>8) level = 8;		
		sprintf(textbuf,"Setting adc_level: %d.\n",level);
        es8388_set_pga_gain(es8388_dev,level);
        local_config->pga = level;
	} else {
		sprintf(textbuf,"Level: %d.\n",local_config->pga);
	}
	print(textbuf);
	return ESP_OK;
}

// Configura la ip a la que se enviara el stream de audio. Si se no se indica
// ninguna ip se configurara la ip del cliente conectado al servidor telnet
esp_err_t set_ip_tx(char *ibuf, esp_err_t (*print)(char *)) {
    esp_err_t ret = ESP_OK;

    if (ibuf == NULL) {     // si no se indica ip por parametro se usa la del equipo conectado por telnet
        const char *ip = tcp_get_last_client_ipv4();
        if (ip != NULL) {
            snprintf(udp_ip_server, sizeof(udp_ip_server), "%s", ip);
            snprintf(textbuf, sizeof(textbuf), "Setting (auto) tx IP: %s.\n", udp_ip_server);
        } else {
            snprintf(textbuf, sizeof(textbuf), "ERROR setting address...\n");
            ret = ESP_FAIL;
        }
    } else {                // si se indica ip por parametro
        size_t n = strnlen(ibuf, sizeof(udp_ip_server));
        if (n >= sizeof(udp_ip_server)) {
            snprintf(textbuf, sizeof(textbuf), "ERROR: IP too long (max %u).\n",
                     (unsigned)(sizeof(udp_ip_server) - 1));
            ret = ESP_ERR_INVALID_ARG;
        } else {
            snprintf(udp_ip_server, sizeof(udp_ip_server), "%s", ibuf);
            snprintf(textbuf, sizeof(textbuf), "Setting (manual) tx IP: %s.\n", udp_ip_server);
        }
    }

    print(textbuf);
    return ret;
}

// Activa o desactiva transimision de audio
esp_err_t start_finish_tx(char *ibuf, esp_err_t (*print)(char *)) {
    esp_err_t ret = ESP_OK;
    tx_on = !tx_on;  // toggle stream state

    snprintf(textbuf, sizeof(textbuf), "Setting Capture: %s\n", (tx_on) ? "ON" : "OFF");
    print(textbuf);

    return ret;
}

// Activa o desactiva recepcion de audio
esp_err_t start_finish_rx(char *ibuf, esp_err_t (*print)(char *)) {
    esp_err_t ret = ESP_OK;
    rx_on = !rx_on;  // toggle stream state

    snprintf(textbuf, sizeof(textbuf), "Setting Reception: %s\n", (rx_on) ? "ON" : "OFF");
    print(textbuf);

    return ret;
}

bool mdns_enabled = true;
bool peer_found = false;
esp_err_t enable_mdns_discovery(char *ibuf, esp_err_t (*print)(char *)) {
    esp_err_t ret = ESP_OK;
    mdns_enabled = !mdns_enabled;

    snprintf(textbuf, sizeof(textbuf), "Setting automatic mDNS disovery: %s\n", (mdns_enabled) ? "ON" : "OFF");
    print(textbuf);

    return ret;
}

esp_err_t restart_mdns_discovery(char *ibuf, esp_err_t (*print)(char *)) {
    esp_err_t ret = ESP_OK;

    snprintf(textbuf, sizeof(textbuf), "Reestarting mDNS discovery...");
    mdns_enabled = true;
    peer_found = false;
    print(textbuf);

    return ret;
}

esp_err_t show_tasks(char *ibuf, esp_err_t (*print)(char *)) {
    static char task_list[2048];

    strcpy(task_list, "Task          State Prio Stack Num\n");
    vTaskList(task_list + strlen(task_list));

    print(task_list);

    return ESP_OK;
}

// Automatic peer discovery using mDNS
static void mdns_discovery(){
    char target_ip[16];
    while(1){
        if(mdns_enabled && !peer_found){
           if(find_mdns_host(target_ip) == ESP_OK){
                ESP_LOGI(TAG, "Peer mDNS encontrado, configurando ip destino: %s", target_ip);
                snprintf(udp_ip_server, sizeof(udp_ip_server), "%s", target_ip);
                beep_confirmacion();
                peer_found = true;
            }else{
                ESP_LOGI(TAG, "Buscando peer mDNS...");
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
        }else{
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}

// SE ENVIA EN FORMATO LITTLE-ENDIAN
void audio_net_tx() {
    int sock;
    struct sockaddr_in dest_addr;
    if (udp_client_create_socket(udp_ip_server, 5002, &dest_addr, &sock) != ESP_OK) {
        ESP_LOGE(TAG, "Error creando socket");
        vTaskDelete(NULL);
    }

    // tamaño minomo del paquete
    const size_t MIN_PACKET_SIZE = 512; // 1 sample = 2 bytes, 256 samples
    
    // buffer de salida udp
    uint8_t tx_buffer[512];       
    size_t accumulated_bytes = 0;
    char current_ip[20] = "";

    while (1) {
        // verificacion si la ip destino a cambiado
        if (strncmp(current_ip, udp_ip_server, sizeof(current_ip)) != 0) {
            strncpy(current_ip, udp_ip_server, sizeof(current_ip));
            dest_addr.sin_addr.s_addr = inet_addr(current_ip);
        }

        size_t bytes_received = 0;
        
        // bytes que faltan para completar el paquete minimo
        size_t bytes_needed = MIN_PACKET_SIZE - accumulated_bytes;
        
        // leo del ringbuffer hasta completar el tamaño minimo del paquete
        uint8_t *audio_chunk = (uint8_t *)xRingbufferReceiveUpTo(
                                    audio_tx_ring_buf, 
                                    &bytes_received, 
                                    portMAX_DELAY, 
                                    bytes_needed
                              );

        if (audio_chunk != NULL) {
            if (tx_on) {
                if (bytes_received > 0) {
                    memcpy(&tx_buffer[accumulated_bytes], audio_chunk, bytes_received);
                    accumulated_bytes += bytes_received;
                }
                
                // envio en chunks para evitar saturar el stack de red LwIP con muchos paquetes pequeños
                if (accumulated_bytes == MIN_PACKET_SIZE) {
                    int ret = udp_client_send(sock, &dest_addr, (char *)tx_buffer, MIN_PACKET_SIZE);
                    
                    if (ret < 0) {
                        // si falla el envio del paquete el stack esta saturado, espero
                        vTaskDelay(pdMS_TO_TICKS(1));
                    }
                    
                    accumulated_bytes = 0;
                }
            } else {
                // si transmision apagada reseteo acumulador
                accumulated_bytes = 0;
            }

            // libero memoria del ringbuffer
            vRingbufferReturnItem(audio_tx_ring_buf, (void *)audio_chunk);
        }
    }
    
    udp_client_close_socket(sock);
    vTaskDelete(NULL);
}



// SE ESPERA RECEPCION EN FORMATO LITTLE-ENDIAN
static esp_err_t audio_net_rx(void *conn) {
    struct udp_server_data *udpData = (struct udp_server_data *)conn;

    // --- DEBUG: Imprimir los primeros 4 bytes del paquete en HEX ---
    //uint8_t *raw = (uint8_t *)config->data;
    //ESP_LOGI(TAG, "RAW BYTES: [%02X][%02X][%02X][%02X]", raw[0], raw[1], raw[2], raw[3]);

   if (audio_rx_ring_buf && rx_on) {
        xRingbufferSend(audio_rx_ring_buf,
                        udpData->data,
                        udpData->len,
                        0);
    }
    return ESP_OK;
}


esp_err_t init_control(main_config *config, i2c_dev_t *es8388_dev_in) {
    esp_err_t ret=ESP_OK;
    local_config = config;
    es8388_dev = es8388_dev_in;
	add_cmd("adlv","Configure adc signal level",control_adc_pga);       // volumen adc
	add_cmd("dalv","Configure dac signal level",control_daclevel);      // volumen dac
    add_cmd("txip","Set tx ip", set_ip_tx);                             // configurar ip destino para envio de stream de audio
    add_cmd("txon","Start/Stop audio transmission", start_finish_tx);   // activar/desactivar transmision de audio
    add_cmd("rxon","Start/Stop audio reception", start_finish_rx);      // activar/desactivar recepcion de audio
    add_cmd("mdns","Start/Stop mdns discovery", enable_mdns_discovery);     // activar/desactiva mdns discovery
    add_cmd("remdns","Reestart mdns", restart_mdns_discovery);           // activar mdns discovery y buscar peer
    add_cmd("tasks", "Show system tasks", show_tasks);

    es8388_set_adc_dac_volume(es8388_dev, ES_MODULE_DAC, (float)40);  // volumen del dac al 40% por defecto


    // SERVIDOR DE CONTROL TELNET
	ret=init_telnet_server();
	if (ret!=ESP_OK) {
		ESP_LOGE(TAG,"Error init telnet control server.");
	}else{
        ESP_LOGI(TAG,"Telnet control server task Started..."); 
    }

    // TAREA TRANSMISION
	xTaskCreate(&audio_net_tx, "audio_net_tx", 4096, NULL, tskIDLE_PRIORITY+4, NULL);
    ESP_LOGI(TAG,"audio_tx server task Started..."); 

    // TAREA RECEPCION
    static struct udp_server_data udp_audio_rx_server;
    udp_audio_rx_server.port = 5002;
    udp_audio_rx_server.name = "audio_net_rx";
    udp_audio_rx_server.action = &audio_net_rx;
    udp_audio_rx_server.priority = tskIDLE_PRIORITY + 4; 
    init_udp_server(&udp_audio_rx_server);
    if (ret!=ESP_OK) {
		ESP_LOGE(TAG,"Error init audio_rx server");
	}else{
        ESP_LOGI(TAG,"audio_rx server task Started..."); 
    }

    // TAREA mDNS disovery
	xTaskCreate(&mdns_discovery, "mdns_discovery", 4096, NULL, tskIDLE_PRIORITY+4, NULL);
    ESP_LOGI(TAG,"mdns discovery task Started..."); 

    return ret;
}
