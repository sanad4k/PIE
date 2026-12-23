#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <sys/mman.h>

#define MAXPATHSIZE 256
#define MAXCMDLEN (2 * MAXPATHSIZE)

int keybinder(const char *button) {
  if (button == NULL || button[0] == '\0') {
    fprintf(stderr, "[actions] No hotkey in menu.conf, defaulting to mouse:275\n");
    button = "mouse:275";
  }

  char *path = malloc(MAXPATHSIZE);
  if (path == NULL)
    return -1;

  ssize_t len = readlink("/proc/self/exe", path, MAXPATHSIZE - 1);
  if (len == -1) {
    free(path);
    return -1;
  }

  /* If the path hit the buffer limit, retry once with double size */
  if (len == MAXPATHSIZE - 1) {
    char *temp = realloc(path, MAXCMDLEN);
    if (temp == NULL) {
      free(path);
      return -1;
    }
    path = temp;
    len = readlink("/proc/self/exe", path, MAXCMDLEN - 1);
    if (len == -1 || len == MAXCMDLEN - 1) {
      printf("path to pie larger than %d\n", MAXCMDLEN);
      free(path);
      return -1;
    }
  }
  path[len] = '\0';
  char *temp = realloc(path, (size_t)len + 1);
  if (temp == NULL) {
    free(path);
    return -1;
  }
  path = temp;
  const char *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
  if (sig != NULL) {
    pid_t pid = fork();
    if (pid == -1) {
      perror("fork for setenvfn failed");
      free(path);
      return -1;
    }
    if (pid == 0) {
      char cmd[MAXCMDLEN];
      snprintf(cmd, sizeof(cmd),
               "pcall(hl.unbind, \"%s\"); hl.bind(\"%s\", hl.dsp.exec_cmd(\"%s "
               "--toggle\"))",
               button, button, path);
      char *args[] = {"hyprctl", "eval", cmd, NULL};
      execvp("hyprctl", args);
      if (errno == ENOENT) {
        char *host_args[] = {"distrobox-host-exec", "hyprctl", "eval", cmd,
                             NULL};
        execvp("distrobox-host-exec", host_args);
      }
      perror("execvp hyprctl failed");
      _exit(1);
    } else {
      int status = 0;
      if (waitpid(pid, &status, 0) == -1 || !WIFEXITED(status) ||
          WEXITSTATUS(status) != 0) {
        fprintf(stderr, "[actions] hyprctl bind failed\n");
        free(path);
        return -1;
      }
    }
  }

  free(path);
  return 0;
}

void key_unbinder(const char *button) {
  const char *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
  if (sig == NULL) {
    return;
  }
  if (button == NULL || button[0] == '\0') {
    button = "mouse:275";
  }

  pid_t pid = fork();
  if (pid == 0) {
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "pcall(hl.unbind, \"%s\")", button);
    char *args[] = {"hyprctl", "eval", cmd, NULL};
    execvp("hyprctl", args);
    if (errno == ENOENT) {
      char *host_args[] = {"distrobox-host-exec", "hyprctl", "eval", cmd,
                           NULL};
      execvp("distrobox-host-exec", host_args);
    }
    _exit(1);
  } else if (pid > 0) {
    waitpid(pid, NULL, 0);
  }
}

bool hyprland_get_cursorpos(double *out_x, double *out_y) {
  if (!out_x || !out_y || !getenv("HYPRLAND_INSTANCE_SIGNATURE")) {
    return false;
  }

  int pipefd[2];
  if (pipe(pipefd) == -1) {
    return false;
  }

  pid_t pid = fork();
  if (pid == -1) {
    close(pipefd[0]);
    close(pipefd[1]);
    return false;
  }

  if (pid == 0) {
    close(pipefd[0]);
    dup2(pipefd[1], STDOUT_FILENO);
    close(pipefd[1]);

    char *args[] = {"hyprctl", "cursorpos", NULL};
    execvp("hyprctl", args);
    if (errno == ENOENT) {
      char *host_args[] = {"distrobox-host-exec", "hyprctl", "cursorpos", NULL};
      execvp("distrobox-host-exec", host_args);
    }
    _exit(1);
  }

  close(pipefd[1]);
  char buf[64] = {0};
  ssize_t n = read(pipefd[0], buf, sizeof(buf) - 1);
  close(pipefd[0]);

  int status = 0;
  if (waitpid(pid, &status, 0) == -1 || !WIFEXITED(status) ||
      WEXITSTATUS(status) != 0 || n <= 0) {
    return false;
  }

  int x = 0, y = 0;
  if (sscanf(buf, "%d, %d", &x, &y) != 2) {
    return false;
  }

  *out_x = (double)x;
  *out_y = (double)y;
  return true;
}

bool run_exec_cmd_at(const char *cmd, int origin_x, int origin_y) {
  if (!cmd || cmd[0] == '\0') {
    return false;
  }

  pid_t pid = fork();
  if (pid < 0) {
    perror("[actions] fork failed");
    return false;
  }

  if (pid == 0) {
    setsid();
    pid_t grand = fork();
    if (grand < 0) {
      _exit(1);
    }
    if (grand == 0) {
      char buf_x[32], buf_y[32];
      snprintf(buf_x, sizeof(buf_x), "%d", origin_x);
      snprintf(buf_y, sizeof(buf_y), "%d", origin_y);
      setenv("MYPIE_ORIGIN_X", buf_x, 1);
      setenv("MYPIE_ORIGIN_Y", buf_y, 1);
      execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
      _exit(127);
    }
    _exit(0);
  }

  waitpid(pid, NULL, 0);
  return true;
}

bool run_exec_cmd(const char *cmd) { return run_exec_cmd_at(cmd, -1, -1); }

bool run_shortcut_cmd(const char *shortcut) {
  if (!shortcut || shortcut[0] == '\0' ||
      !getenv("HYPRLAND_INSTANCE_SIGNATURE")) {
    return false;
  }

  char arg[256];
  const char *comma1 = strchr(shortcut, ',');
  const char *comma2 = comma1 ? strchr(comma1 + 1, ',') : NULL;
  if (comma2 != NULL) {
    snprintf(arg, sizeof(arg), "%s", shortcut);
  } else {
    snprintf(arg, sizeof(arg), "%s, activewindow", shortcut);
  }

  pid_t pid = fork();
  if (pid < 0) {
    perror("[actions] fork for shortcut failed");
    return false;
  }

  if (pid == 0) {
    setsid();
    pid_t grand = fork();
    if (grand < 0) {
      _exit(1);
    }
    if (grand == 0) {
      char *args[] = {"hyprctl", "dispatch", "sendshortcut", arg, NULL};
      execvp("hyprctl", args);
      if (errno == ENOENT) {
        char *host_args[] = {"distrobox-host-exec", "hyprctl", "dispatch",
                             "sendshortcut", arg, NULL};
        execvp("distrobox-host-exec", host_args);
      }
      _exit(127);
    }
    _exit(0);
  }

  waitpid(pid, NULL, 0);
  return true;
}
