#ifndef IPC_H
#define IPC_H

#include <stdbool.h>

char *returnsocketpath(void);
int   init_ipc_server(void);
int   read_ipc_command(int server_fd, char *cmd, char *arg, int arg_size);
int   send_ipc_command(char cmd);
int   send_ipc_shader(const char *name);
bool  isdaemonactive(void);

#endif /* IPC_H */
