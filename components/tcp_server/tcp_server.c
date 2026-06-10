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

#define KEEPALIVE_IDLE              7200
#define KEEPALIVE_INTERVAL          75
#define KEEPALIVE_COUNT             9


#include "esp_log.h"
#include "logger.h"
#include "command.h"
#include "tcp_server.h"

#define TAG "tcp_server"

static struct server_data server;
static void *local_conn = NULL;
const char msg_mem_err[] = "No Memory.\n\r";
const char void_cmd[] = "Empty command.\n\r>";
const char msg_netcon[] = "netconn_write error\n\r";

char s_last_client_ipv4[128];   // ip address of the last connected client

const char *tcp_get_last_client_ipv4(void) {
    return (s_last_client_ipv4[0] != '\0') ? s_last_client_ipv4 : NULL;
}

static void log_socket_error(const char *tag, const int sock, const int err, const char *name, const char *message)
{
    ESP_LOGE(tag, "[%s][sock=%d]: %s\n"
                  "error=%d: %s", name, sock, message, err, strerror(err));
}

int tcp_server_disconnect(struct server_data *config) {
int  sock = config->socket;
	if (sock==-1) return -1;

	shutdown(sock, 0);
	close(sock);
	ESP_LOGI(TAG,"[%s] Client Disconnected.\n", config->name);

	return ESP_OK;
}

static esp_err_t tcp_server_netconn_serve(int socket, struct server_data *config) {
	ESP_LOGI(TAG,"[%s] Client Connected.\n", config->name);
	config->socket=socket;
	config->action((void *)config);
	ESP_LOGI(TAG,"[%s] Client Disconnected.\n", config->name);
	return ESP_OK;
}

/**
 * @brief Main program for tcp server
 *        @note
 *        This function start the TCP server using netconn services
 *        Call to start serving TCP port
 *
 * @param 	pvParameters	connection parameters
 */
static void tcp_server(void *pvParameters) {
    char addr_str[128];
    int addr_family = AF_INET;
    int ip_protocol = 0;
    int keepAlive = 1;
    int keepIdle = KEEPALIVE_IDLE;
    int keepInterval = KEEPALIVE_INTERVAL;
    int keepCount = KEEPALIVE_COUNT;
    struct sockaddr_storage dest_addr;
	struct server_data *config= (struct server_data *) pvParameters;

	// Configure conection
    struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
    dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr_ip4->sin_family = AF_INET;
    dest_addr_ip4->sin_port = htons(config->port);
    ip_protocol = IPPROTO_IP;
	//LISTEN
    int listen_sock = socket(addr_family, SOCK_STREAM, ip_protocol);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "[%s] Unable to create socket: errno %d", config->name, errno);
        vTaskDelete(NULL);
        return;
    }
    int opt = 1;
	setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
	ESP_LOGI(TAG, "[%s] Socket created", config->name);

    int err = bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err != 0) {
        ESP_LOGE(TAG, "[%s] Socket unable to bind: errno %d", config->name, errno);
        ESP_LOGE(TAG, "IPPROTO: %d", addr_family);
        goto CLEAN_UP;
    }
    ESP_LOGI(TAG, "[%s] Socket bound, port %d", config->name, config->port);

    err = listen(listen_sock, 1);
    if (err != 0) {
        ESP_LOGE(TAG, "[%s] Error occurred during listen: errno %d", config->name, errno);
        goto CLEAN_UP;
    }

    while (1) {
        ESP_LOGI(TAG, "[%s] Socket listening", config->name);

        struct sockaddr_storage source_addr; 
        socklen_t addr_len = sizeof(source_addr);
        int sock = accept(listen_sock, (struct sockaddr *)&source_addr, &addr_len);
        if (sock < 0) {
            ESP_LOGE(TAG, "[%s] Unable to accept connection: errno %d", config->name, errno);
            break;
        }
        // Set tcp keepalive option
        setsockopt(sock, SOL_SOCKET, SO_KEEPALIVE, &keepAlive, sizeof(int));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPIDLE, &keepIdle, sizeof(int));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPINTVL, &keepInterval, sizeof(int));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPCNT, &keepCount, sizeof(int));
        // Convert ip address to string
        if (source_addr.ss_family == PF_INET) {
            inet_ntoa_r(((struct sockaddr_in *)&source_addr)->sin_addr, addr_str, sizeof(addr_str) - 1);
            strncpy(s_last_client_ipv4, addr_str, sizeof(s_last_client_ipv4) - 1);      // guardo la ip del cliente conectado
            s_last_client_ipv4[sizeof(s_last_client_ipv4) - 1] = '\0';
        } else {
            s_last_client_ipv4[0] = '\0';
        }		
        ESP_LOGI(TAG, "[%s] Socket accepted ip address: %s", config->name, addr_str);
		tcp_server_netconn_serve(sock,config);
        shutdown(sock, 0);
        close(sock);
	} 

CLEAN_UP:
	ESP_LOGC(TAG,"[%s] TCP_SERVER Shutdown.", config->name);
    close(listen_sock);
    vTaskDelete(NULL);	
}

int print_net(char * x, struct server_data *config) {
    return put_tcp_data(x,strlen(x),config);
}

int get_tcp_data(char **data, struct server_data *config) {
    int sock = config->socket;
    int len = recv(sock, config->data, 256U, 0);
    *data=config->data;
    if (len < 0) {
        if (errno == EINPROGRESS || errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;   // Not an error
        }
        if (errno == ENOTCONN) {
            ESP_LOGW(TAG, "[%s] [sock=%d]: Connection closed", config->name, sock);
            return -2;  // Socket has been disconnected
        }
        log_socket_error(TAG, sock, errno, config->name, "Error occurred during receiving");
        return -1;
    }

    return len;
}

int put_tcp_data(char *data, int len, struct server_data *config) {
    int sock = config->socket; 
    int to_write = len;

    while (to_write > 0) {
        int written = send(sock, data + (len - to_write), to_write, 0);
        if (written < 0 && errno != EINPROGRESS && errno != EAGAIN && errno != EWOULDBLOCK) {
            log_socket_error(TAG, sock, errno, config->name, "Error occurred during sending");
            return -1;
        }
        to_write -= written;
    }
    return len;
}

int tcp_set_nonblocking(struct server_data *config, bool blocking) {
	int socket = config->socket; 
    int flags,ret;
    flags = fcntl(socket,F_GETFL,0);
   // assert(flags != -1);
    if (blocking) ret=fcntl(socket, F_SETFL, flags & ~O_NONBLOCK);
	else ret=fcntl(socket, F_SETFL, flags | O_NONBLOCK);
    if (ret == -1) {
        log_socket_error(TAG, socket, errno, config->name, "Unable to set socket non blocking");
    }
	return ESP_OK;
}


/**
 * @brief Init Server starting server task
 *        @note
 *        This function start the server task that init the tcp server
 *        Call to start serving TCP port
 *
 */
esp_err_t init_server(struct server_data *config) {
    if (config==NULL) return ESP_FAIL;

    config->data = GET_MEM(256U);
    if (config->data == NULL) {
        ESP_LOGE(TAG, "[%s] %s", config->name, msg_mem_err);
        return ESP_FAIL;
    }  
	//Start server task
	xTaskCreate(&tcp_server, "tcp_server", 4096, (void *) config, tskIDLE_PRIORITY+1, NULL);

	return ESP_OK;
}

static esp_err_t print_str(char *cadena) {
  //ESP_LOGD(TAG, "Printing: conn: %p", local_conn);
  print_net(cadena, local_conn);
  return ESP_OK;
}

//#define MIN(X, Y) (((X) < (Y)) ? (X) : (Y))

void basic_io_readline(char *prompt, char *line, int16_t len) {
  char *buf;
  int slen;

  print_net(prompt, local_conn);
  //while (data_tcp_available(local_conn) != ESP_OK) vPortYield();
  slen = get_tcp_data(&buf, local_conn);
  strncpy(line, buf, MIN(len, slen));
}

static esp_err_t servidor(void *conn) {
  bool end = false;
  int i,len;
  char *old_cadena, *cadena, *data, *buffer;

  local_conn = conn;
  buffer = GET_MEM(256U);
  if (buffer == NULL) {
    ESP_LOGE(TAG, "%s", msg_mem_err);
    return ESP_FAIL;
  }  
  cadena = GET_MEM(256U);
  if (cadena == NULL) {
    ESP_LOGE(TAG, "%s", msg_mem_err);
    free(buffer);
    return ESP_FAIL;
  }
  old_cadena = GET_MEM(256U);
  if (old_cadena == NULL) {
    ESP_LOGE(TAG, "%s", msg_mem_err);
    free(buffer);
    free(cadena);    
    return ESP_FAIL;
  }
  print_net("\xFF\xFB\x1\xFF\xFB\x3\xFF\xFC\x22\xFF\xFD\x00\x00", conn);
  strcpy(cadena, " Welcome to the Telemetry Server.");
  print_net(cadena, conn);
  sprintf(buffer,"\n\r%s>",prompt());
  print_net(buffer, conn);    

    strcpy(old_cadena, "ls");
    i = 0;
    end = false;
    do {
        len = get_tcp_data(&data, conn);
        if (len<0) {
            ESP_LOGI(TAG,"Connection break");
            end = true;
            break;
        } else if (len == 0) continue;
        //hex_dump("Receved",(uint8_t *)data,len);
        memcpy(cadena + i, data, len);
        i += len;
        if (*cadena == 0xFF) i = 0;
        else if (*(cadena + i - 1) == 0x7F) {
            i-=1;
            //ESP_LOGI(TAG,"Detected backspace");
            if (i>0) {
                print_net("\x08 \x08", conn);
                i-=1;
            }
        } else if ((len>1) && ((*(cadena + i - 2) == 0xC2) || (*(cadena + i - 2) == 0xC3))) {
            i-=2;
        } else if ((len>2) && (*(cadena + i - 3) == 0xE2)) {
            i-=3;
        } else if ((*(cadena + i - 1) == 0x41) && (*(cadena + i - 2) == 0x5B) && (*(cadena + i - 3) == 0x1B)) {
            //ESP_LOGI(TAG,"Detected up arrow key");
            sprintf(buffer,"\r%s>",prompt());
            print_net(buffer, conn);        
            print_net(old_cadena, conn);
            strcpy(cadena, old_cadena);
            i = strlen(cadena);
        } else if (*data == 0x1B) {continue;
        } else if (*(cadena + i - 1) == 0x0A) {
            print_net("\n\r", conn);
            *(cadena + i - 2) = 0;
            if (len>2) put_tcp_data(data-2, len, conn);
            strcpy(old_cadena, cadena);
            if (i > 1) {
                //ESP_LOGI(TAG, "Calling command: -%s-", cadena);
                command(cadena, print_str, &end);        
            } else {
                print_net((char *)void_cmd, conn);
            }
            sprintf(buffer,"\n\r%s>",prompt());
            print_net(buffer, conn);
            i = 0;
        } else {
        // echo
        //if (strstr(data, "\x1B") == NULL) 
        put_tcp_data(data, len, conn);
        } 
    } while (!end);
  free(cadena);
  free(buffer);
  free(old_cadena);    
  if (end) {
    tcp_server_disconnect(conn);
    return ESP_END;
  }
  else return ESP_OK;
}

esp_err_t init_telnet_server(void) {
	esp_err_t ret;
    static char name[] = "telnet_server";

	server.port=23;
	server.action = &servidor;
    server.name = &name[0];
	ret=init_server(&server);
	if (ret!=ESP_OK) {
		ESP_LOGE(TAG,"Error init telnet server.");
	}
	return ret;
}


