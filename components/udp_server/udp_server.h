#ifdef __cplusplus
extern "C" {
#endif

#ifndef UDPSERVER_H
#define UDPSERVER_H

#ifndef ESP_END
#define ESP_END -2
#endif

struct udp_server_data {
	esp_err_t (*action)(void*);
    char *name;
	int port;
    int listen_sock;
    int socket;
    char *data;
    int len;
    char *addr_str;
    int priority;
};

/**
 * @brief Init Server starting server task
 *        @note
 *        This function start the server task that init the udp server
 *        Call to start serving UDP port
 *
 */
esp_err_t init_udp_server(struct udp_server_data *config);

// int print_udp_net(char * x, struct udp_server_data *config);

// int get_udp_data(char **data, struct udp_server_data *config);

// int put_udp_data(char *data,int len, struct udp_server_data *config);

#endif // ifdef UDPSERVER_H

#ifdef __cplusplus
}
#endif
