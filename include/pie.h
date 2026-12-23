#ifndef PIE_H
#define PIE_H

#include <stdio.h>

#define MAX_SLICES 15

struct pie_content;

struct slice {
  char *name;
  char *exec;
  char *icon;
  char *shortcut;
  struct pie_content *childpie;
};

struct pie_content {
  char *keybind;
  char *center_name;
  char *center_icon;
  int slice_count;
  struct slice slices[MAX_SLICES];
};

void readConfig(struct pie_content *pie);
void freeConfig(struct pie_content *pie);
struct pie_content *makechild(char *childname, FILE *fp);
void to_lowercase(char *str);

#endif
