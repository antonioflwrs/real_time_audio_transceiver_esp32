#ifdef __cplusplus
extern "C" {
#endif

#ifndef COMMAND_H
#define COMMAND_H

#include "esp_err.h"
#include <stdbool.h>

typedef struct node cmd_node_t;

esp_err_t add_cmd(char *cmd, char *help_msg, esp_err_t (*action)(char *,esp_err_t (*f)( char *)));

esp_err_t command(char *ibuf,esp_err_t (*print)(char *), bool *end);

char *prompt(void);

#endif // ifdef COMMAND_H

#ifdef __cplusplus
}
#endif
