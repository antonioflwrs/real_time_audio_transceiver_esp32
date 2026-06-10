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
#include "udp_server.h"

#define TAG "udp_server"

static const char msg_mem_err[] = "No Memory.\n\r";

// static void log_socket_error(const char *tag, const int sock, const int err, const char *name, const char *message) {
//     ESP_LOGE(tag, "[%s][sock=%d]: %s\n"
//                   "error=%d: %s", name, sock, message, err, strerror(err));
// }

esp_err_t udp_server_disconnect(struct udp_server_data *config) {
int  sock = config->socket;
	if (sock==-1) return ESP_FAIL;

	shutdown(sock, 0);
	close(sock);
	ESP_LOGI(TAG,"[%s] Client Disconnected.\n", config->name);

	return ESP_OK;
}

// static esp_err_t udp_server_netconn_serve(int socket, struct udp_server_data *config) {
// 	ESP_LOGI(TAG,"[%s] Client Connected.\n", config->name);
// 	config->socket=socket;
// 	config->action((void *)config);
// 	ESP_LOGI(TAG,"[%s] Client Disconnected.\n", config->name);
// 	return ESP_OK;
// }

/**
 * @brief Main program for udp server
 *        @note
 *        This function start the TCP server using netconn services
 *        Call to start serving TCP port
 *
 * @param 	pvParameters	connection parameters
 */
static void udp_server(void *pvParameters) {
    char rx_buffer[1024];
    char addr_str[128];
    int addr_family = AF_INET;
    int ip_protocol = 0;
    struct sockaddr_in6 dest_addr;
	struct udp_server_data *config= (struct udp_server_data *) pvParameters;    

    while(1) {
    struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
    dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr_ip4->sin_family = AF_INET;
    dest_addr_ip4->sin_port = htons(config->port);
    ip_protocol = IPPROTO_IP;

    int sock = socket(addr_family, SOCK_DGRAM, ip_protocol);
    if (sock < 0) {
        ESP_LOGE(TAG, "[%s] Unable to create socket: errno %d", config->name, errno);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "[%s] Socket created", config->name);
    int enable = 1;
    lwip_setsockopt(sock, IPPROTO_IP, IP_PKTINFO, &enable, sizeof(enable));

    // Set timeout
    struct timeval timeout;
    timeout.tv_sec = 10;
    timeout.tv_usec = 0;
    setsockopt (sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);

    int err = bind(sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err < 0) {
        ESP_LOGE(TAG, "[%s] Socket unable to bind: errno %d", config->name, errno);
    }
    ESP_LOGI(TAG, "[%s] Socket bound, port %d", config->name, config->port);

    struct sockaddr_storage source_addr; // Large enough for both IPv4 or IPv6
    socklen_t socklen = sizeof(source_addr);

    struct iovec iov;
    struct msghdr msg;
    //struct cmsghdr *cmsgtmp;
    u8_t cmsg_buf[CMSG_SPACE(sizeof(struct in_pktinfo))];

    iov.iov_base = rx_buffer;
    iov.iov_len = sizeof(rx_buffer);
    msg.msg_control = cmsg_buf;
    msg.msg_controllen = sizeof(cmsg_buf);
    msg.msg_flags = 0;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_name = (struct sockaddr *)&source_addr;
    msg.msg_namelen = socklen;

    ESP_LOGI(TAG, "[%s] Waiting for data", config->name);
    while (1) {
        int len = recvmsg(sock, &msg, 0);
        // Error occurred during receiving
        if (len < 0) {
            if (errno != 11) {
                ESP_LOGE(TAG, "[%s] recvfrom failed: errno %d", config->name, errno);                
                break;
            }
        } else {
            // Data received. Get the sender's ip address as string
            if (source_addr.ss_family == PF_INET) {
                inet_ntoa_r(((struct sockaddr_in *)&source_addr)->sin_addr, addr_str, sizeof(addr_str) - 1);        
                // for ( cmsgtmp = CMSG_FIRSTHDR(&msg); cmsgtmp != NULL; cmsgtmp = CMSG_NXTHDR(&msg, cmsgtmp) ) {
                //     if ( cmsgtmp->cmsg_level == IPPROTO_IP && cmsgtmp->cmsg_type == IP_PKTINFO ) {
                //         struct in_pktinfo *pktinfo;
                //         pktinfo = (struct in_pktinfo*)CMSG_DATA(cmsgtmp);
                //         //ESP_LOGI(TAG, "dest ip: %s", inet_ntoa(pktinfo->ipi_addr));
                //     }
                // }
            }

            rx_buffer[len] = 0; // Null-terminate whatever we received and treat like a string...
            //ESP_LOGI(TAG, "[%s] Received %d bytes from %s:", config->name, len, addr_str);
            //ESP_LOGI(TAG, "[%s] %s", config->name, rx_buffer);
	        config->socket=sock;
            config->data=rx_buffer;
            config->len=len;
            config->addr_str=&addr_str[0];
	        config->action((void *)config);
            // int err = sendto(sock, rx_buffer, len, 0, (struct sockaddr *)&source_addr, sizeof(source_addr));
            // if (err < 0) {
            //     ESP_LOGE(TAG, "[%s] Error occurred during sending: errno %d", config->name, errno);
            //     break;
            //     }
            }
        }
        if (sock != -1) {
            ESP_LOGE(TAG, "[%s] Shutting down socket and restarting...", config->name);
            shutdown(sock, 0);
            close(sock);
        }
    }    
    vTaskDelete(NULL);    
}


// int print_udp_net(char * x, struct udp_server_data *config) {
//     return put_udp_data(x,strlen(x),config);
// }

// int get_udp_data(char **data, struct udp_server_data *config) {
//     int sock = config->socket;
//     int len = recv(sock, config->data, 256U, 0);
//     *data=config->data;
//     if (len < 0) {
//         if (errno == EINPROGRESS || errno == EAGAIN || errno == EWOULDBLOCK) {
//             return 0;   // Not an error
//         }
//         if (errno == ENOTCONN) {
//             ESP_LOGW(TAG, "[%s] [sock=%d]: Connection closed", config->name, sock);
//             return -2;  // Socket has been disconnected
//         }
//         log_socket_error(TAG, sock, errno, config->name, "Error occurred during receiving");
//         return -1;
//     }

//     return len;
// }

// int put_udp_data(char *data, int len, struct udp_server_data *config) {
//     int sock = config->socket; 
//     int to_write = len;

//     while (to_write > 0) {
//         int written = send(sock, data + (len - to_write), to_write, 0);
//         if (written < 0 && errno != EINPROGRESS && errno != EAGAIN && errno != EWOULDBLOCK) {
//             log_socket_error(TAG, sock, errno, config->name, "Error occurred during sending");
//             return -1;
//         }
//         to_write -= written;
//     }
//     return len;
// }


/**
 * @brief Init Server starting server task
 *        @note
 *        This function start the server task that init the tcp server
 *        Call to start serving TCP port
 *
 */
esp_err_t init_udp_server(struct udp_server_data *config) {
    if (config==NULL) return ESP_FAIL;

    config->data = GET_MEM(256U);
    if (config->data == NULL) {
        ESP_LOGE(TAG, "[%s] %s", config->name, msg_mem_err);
        return ESP_FAIL;
    }  
	//Start server task
	xTaskCreate(&udp_server, config->name, 4096, (void *) config, config->priority, NULL);

	return ESP_OK;
}

// static esp_err_t print_str(char *cadena) {
//   //ESP_LOGD(TAG, "Printing: conn: %p", local_conn);
//   print_udp_net(cadena, local_conn);
//   return ESP_OK;
// }


