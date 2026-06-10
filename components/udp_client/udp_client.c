#include <string.h>
#include <sys/param.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include <lwip/netdb.h>

#include "esp_log.h"
#include "logger.h"
#include "command.h"
#include "udp_client.h"

#define TAG "udp_client"

#define PORT 5002

// crear socket
esp_err_t udp_client_create_socket(const char *server, uint16_t port, struct sockaddr_in *dest_addr, int* sock){
    int addr_family = AF_INET;
    int ip_protocol = IPPROTO_IP;

    *sock = socket(addr_family, SOCK_DGRAM, ip_protocol);
    if (*sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        return ESP_FAIL;
    }

    memset(dest_addr, 0, sizeof(struct sockaddr_in));
    dest_addr->sin_family = AF_INET;
    dest_addr->sin_port = htons(port);
    dest_addr->sin_addr.s_addr = inet_addr(server);

    struct timeval timeout;
    timeout.tv_sec = 1;
    timeout.tv_usec = 0;
    setsockopt(*sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    return ESP_OK;
}

// enviar datos con socket previamente creado
esp_err_t udp_client_send(int sock, struct sockaddr_in *dest_addr, char *data, uint16_t size){
    esp_err_t ret = ESP_OK;
    if (size < 1 || data == NULL){
        ret = ESP_FAIL;
    }else{
        int err = sendto(sock, data, size, 0, (struct sockaddr *)dest_addr, sizeof(struct sockaddr_in));
        if (err < 0) {
            ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
            ret = ESP_FAIL;
        }
    }
    return ret;
}

// cerrar socket
void udp_client_close_socket(int sock){
    if (sock >= 0) {
        shutdown(sock, 0);
        close(sock);
    }
}

// enfoque monolitico, crea socket, envia datos y cierra socket
esp_err_t send_udp_client_mono(char *server, char *data, uint16_t size) {
    int addr_family = 0;
    int ip_protocol = 0;

    // valido si data son cadenas de texto, no apto para señales u otros datos
    if (size==0) size = strlen(data);
    struct sockaddr_in dest_addr;
    dest_addr.sin_addr.s_addr = inet_addr(server);
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(PORT);
    addr_family = AF_INET;
    ip_protocol = IPPROTO_IP;

    int sock = socket(addr_family, SOCK_DGRAM, ip_protocol);
    if (sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        return ESP_FAIL;
    }
    // Set timeout
    struct timeval timeout;
    timeout.tv_sec = 1;
    timeout.tv_usec = 0;
    setsockopt (sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);

    //ESP_LOGI(TAG, "Socket created, sending to %s:%d", server, PORT);

    int err = sendto(sock, data, size, 0, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err < 0) {
        ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
        shutdown(sock, 0);
        close(sock);
        return ESP_FAIL;
    }
    //ESP_LOGI(TAG, "Message sent");
    shutdown(sock, 0);
    close(sock);
    return ESP_OK;

}