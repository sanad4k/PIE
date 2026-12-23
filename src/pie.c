#include "pie.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void to_lowercase(char *str) {
  if (str == NULL)
    return;

  for (size_t i = 0; str[i] != '\0'; i++) {
    str[i] = (char)tolower((unsigned char)str[i]);
  }
}

static char *trim_whitespace(char *str) {
  while (*str && isspace((unsigned char)*str))
    str++;

  size_t len = strlen(str);
  while (len > 0 && isspace((unsigned char)str[len - 1])) {
    str[--len] = '\0';
  }
  return str;
}

void readConfig(struct pie_content *pie) {
  const char *home = getenv("HOME");
  if (home == NULL) {
    fprintf(stderr, "[pie] HOME environment variable is not set\n");
    return;
  }

  char path[512];
  snprintf(path, sizeof(path), "%s/.config/mypie/menu.conf", home);
  FILE *fp = fopen(path, "r");
  if (fp == NULL) {
    perror("Failed to open menu.conf");
    return;
  }

  char line[1024];
  while (fgets(line, sizeof(line), fp) != NULL) {
    char *key = strtok(line, "=\r\n");
    if (key == NULL)
      continue;

    key = trim_whitespace(key);
    if (key[0] == '\0' || key[0] == '#')
      continue;

    to_lowercase(key);
    if (strcmp(key, "[slice]") == 0) {
      if (pie->slice_count < MAX_SLICES) {
        pie->slice_count++;
      } else {
        fprintf(stderr, "[pie] Max slices (%d) reached\n", MAX_SLICES);
      }
      continue;
    }

    char *val = strtok(NULL, "\r\n");
    if (val == NULL)
      continue;
    val = trim_whitespace(val);

    if (strcmp(key, "hotkey") == 0) {
      free(pie->keybind);
      pie->keybind = strdup(val);
    } else if (strcmp(key, "center_name") == 0) {
      free(pie->center_name);
      pie->center_name = strdup(val);
    } else if (strcmp(key, "center_icon") == 0) {
      free(pie->center_icon);
      pie->center_icon = strdup(val);
    } else if (pie->slice_count > 0) {
      struct slice *cur = &pie->slices[pie->slice_count - 1];
      if (strcmp(key, "name") == 0) {
        free(cur->name);
        cur->name = strdup(val);
      } else if (strcmp(key, "exec") == 0) {
        free(cur->exec);
        cur->exec = strdup(val);
      } else if (strcmp(key, "icon") == 0) {
        free(cur->icon);
        cur->icon = strdup(val);
      } else if (strcmp(key, "shortcut") == 0) {
        free(cur->shortcut);
        cur->shortcut = strdup(val);
      } else if (strcmp(key, "child") == 0) {
        if (cur->childpie) {
          freeConfig(cur->childpie);
          free(cur->childpie);
        }
        cur->childpie = makechild(val, fp);
      }
    }
  }

  fclose(fp);
}

void freeConfig(struct pie_content *pie) {
  if (!pie)
    return;

  free(pie->keybind);
  pie->keybind = NULL;
  free(pie->center_name);
  pie->center_name = NULL;
  free(pie->center_icon);
  pie->center_icon = NULL;

  for (int i = 0; i < pie->slice_count; i++) {
    free(pie->slices[i].name);
    free(pie->slices[i].exec);
    free(pie->slices[i].icon);
    free(pie->slices[i].shortcut);
    if (pie->slices[i].childpie) {
      freeConfig(pie->slices[i].childpie);
      free(pie->slices[i].childpie);
    }
  }
  pie->slice_count = 0;
}

struct pie_content *makechild(char *childname, FILE *fp) {
  if (fp == NULL || childname == NULL) {
    return NULL;
  }

  struct pie_content *pie = calloc(1, sizeof(struct pie_content));
  if (pie == NULL) {
    perror("calloc for childpie failed");
    return NULL;
  }

  int body = 0;
  char childstart[64];
  char childend[68];
  snprintf(childstart, sizeof(childstart), "%s", childname);
  to_lowercase(childstart);
  snprintf(childend, sizeof(childend), "%send", childstart);

  char line[1024];
  while (fgets(line, sizeof(line), fp) != NULL) {
    char *key = strtok(line, "=\r\n");
    if (key == NULL)
      continue;

    key = trim_whitespace(key);
    if (key[0] == '\0' || key[0] == '#')
      continue;

    to_lowercase(key);
    if (body == 0) {
      if (strcmp(key, childstart) == 0) {
        body = 1;
      }
      continue;
    }

    if (strcmp(key, childend) == 0) {
      return pie;
    }

    if (strcmp(key, "[slice]") == 0) {
      if (pie->slice_count < MAX_SLICES) {
        pie->slice_count++;
      } else {
        fprintf(stderr, "[pie] Max slices (%d) reached\n", MAX_SLICES);
      }
      continue;
    }

    char *val = strtok(NULL, "\r\n");
    if (val == NULL)
      continue;
    val = trim_whitespace(val);

    if (strcmp(key, "hotkey") == 0) {
      free(pie->keybind);
      pie->keybind = strdup(val);
    } else if (strcmp(key, "center_name") == 0) {
      free(pie->center_name);
      pie->center_name = strdup(val);
    } else if (strcmp(key, "center_icon") == 0) {
      free(pie->center_icon);
      pie->center_icon = strdup(val);
    } else if (pie->slice_count > 0) {
      struct slice *cur = &pie->slices[pie->slice_count - 1];
      if (strcmp(key, "name") == 0) {
        free(cur->name);
        cur->name = strdup(val);
      } else if (strcmp(key, "exec") == 0) {
        free(cur->exec);
        cur->exec = strdup(val);
      } else if (strcmp(key, "icon") == 0) {
        free(cur->icon);
        cur->icon = strdup(val);
      } else if (strcmp(key, "shortcut") == 0) {
        free(cur->shortcut);
        cur->shortcut = strdup(val);
      } else if (strcmp(key, "child") == 0) {
        if (cur->childpie) {
          freeConfig(cur->childpie);
          free(cur->childpie);
        }
        cur->childpie = makechild(val, fp);
      }
    }
  }

  freeConfig(pie);
  free(pie);
  return NULL;
}
