#include "ipc.h"
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#define SOCKNAME "mypie.sock"

char *returnsocketpath(void) {
  static char path[108];
  const char *dir = getenv("XDG_RUNTIME_DIR");

  if (dir == NULL || dir[0] != '/') {
    dir = "/tmp";
  }

  snprintf(path, sizeof(path), "%s/%s", dir, SOCKNAME);
  return path;
}

int init_ipc_server(void) {
  int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
  char *path = returnsocketpath();

  if (server_fd == -1) {
    perror("socket");
    exit(EXIT_FAILURE);
  }
  struct sockaddr_un addr;
  memset(&addr, 0, sizeof(addr)); // zero out memory
  addr.sun_family = AF_UNIX;      // it's a UNIX local socket
  snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);

  unlink(path);

  if (bind(server_fd, (const struct sockaddr *)&addr, sizeof(addr)) == -1) {
    perror("failed to bind socket");
    close(server_fd);
    exit(EXIT_FAILURE);
  }

  if (listen(server_fd, 5) == -1) {
    perror("listen");
    close(server_fd);
    exit(EXIT_FAILURE);
  }
  printf("server is listening !! \n");

  return server_fd;
}

int read_ipc_command(int server_fd, char *cmd, char *arg, int arg_size) {
  int client_fd = accept(server_fd, NULL, NULL);
  if (client_fd == -1) {
    return -1;
  }

  ssize_t bytes = read(client_fd, cmd, 1);
  if (arg && arg_size > 0) {
    arg[0] = '\0';
    if (bytes == 1 && *cmd == 'S') {
      int total = 0;
      while (total < arg_size - 1) {
        ssize_t n = read(client_fd, arg + total, (size_t)(arg_size - 1 - total));
        if (n <= 0)
          break;
        total += (int)n;
      }
      arg[total] = '\0';
      while (total > 0 && (arg[total - 1] == '\n' || arg[total - 1] == '\r')) {
        arg[--total] = '\0';
      }
    }
  }

  close(client_fd);
  return (bytes == 1) ? 0 : -1;
}

int send_ipc_command(char cmd) {
  // 1. Create a socket
  int sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (sock == -1) {
    return -1;
  }

  // 2. Fill in the daemon's address
  struct sockaddr_un addr;
  memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", returnsocketpath());

  // 3. connect() dials the daemon's socket
  if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
    close(sock);
    return -1; // Daemon is probably not running
  }

  // 4. Send the 1-byte command ('T') and close
  write(sock, &cmd, 1);
  close(sock);
  return 0;
}

int send_ipc_shader(const char *name) {
  if (!name || name[0] == '\0') {
    return -1;
  }
  int sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (sock == -1) {
    return -1;
  }

  struct sockaddr_un addr;
  memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", returnsocketpath());

  if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
    close(sock);
    return -1;
  }

  char cmd = 'S';
  write(sock, &cmd, 1);
  write(sock, name, strlen(name));
  close(sock);
  return 0;
}

bool isdaemonactive(void) {
  bool status = false;
  int sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (sock == -1) {
    return false;
  }
  struct sockaddr_un addr;
  memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", returnsocketpath());
  if (connect(sock, (const struct sockaddr *)&addr, sizeof(addr)) == 0) {
    status = true;
  }
  close(sock);
  return status;
}
