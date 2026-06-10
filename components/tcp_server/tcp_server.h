#ifdef __cplusplus
extern "C" {
#endif

#ifndef TCPSERVER_H
#define TCPSERVER_H

#define ESP_END -2

/**
 * @brief Init Server starting server task
 *        @note
 *        This function start the server task that init the tcp server
 *        Call to start serving TCP port
 *
 */

struct server_data {
	esp_err_t (*action)(void*);
    char *name;
	int port;
    int listen_sock;
    int socket;
    char *data;
    int priority;
};

int init_server(struct server_data *config);

int print_net(char * x, struct server_data *config);

int get_tcp_data(char **data, struct server_data *config);

int put_tcp_data(char *data,int len, struct server_data *config);

int tcp_server_disconnect(struct server_data *config);

int tcp_set_nonblocking(struct server_data *config, bool blocking);

esp_err_t init_telnet_server(void);

const char *tcp_get_last_client_ipv4(void);     // devuelve la ip del cliente conectado al servidor telnet

#endif // ifdef TCPSERVER_H

#ifdef __cplusplus
}
#endif
