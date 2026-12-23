#ifndef X_H
#define X_H

#include <stdbool.h>

int keybinder(const char *key);
void key_unbinder(const char *key);
bool hyprland_get_cursorpos(double *out_x, double *out_y);
bool run_exec_cmd(const char *cmd);
bool run_exec_cmd_at(const char *cmd, int origin_x, int origin_y);
bool run_shortcut_cmd(const char *shortcut);

#endif
