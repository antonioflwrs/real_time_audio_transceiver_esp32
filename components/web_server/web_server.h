#define CONFIG_EXAMPLE_HTTPD_CONN_CLOSE_HEADER

esp_err_t init_webserver(esp_err_t (*action)(char *));

esp_err_t ws_send(char *buf);

esp_err_t ws_send_binary(char *buf, int len);

