#ifdef __cplusplus
extern "C" {
#endif

#ifndef UDPCLIENT_H
#define UDPCLIENT_H

#include "esp_err.h"
#include <lwip/sockets.h>

// enfoque monolitico, crea socket, envia datos y cierra socket
esp_err_t send_udp_client_mono(char *server, char *data, uint16_t size);

// enfoque distribuido, posibilidad de reutiizar el socket
esp_err_t udp_client_create_socket(const char *server, uint16_t port, struct sockaddr_in *dest_addr, int* sock);
esp_err_t udp_client_send(int sock, struct sockaddr_in *dest_addr, char *data, uint16_t size);
void udp_client_close_socket(int sock);

#endif // ifdef UDPCLIENT_H

#ifdef __cplusplus
}
#endif
