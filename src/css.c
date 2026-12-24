#include "css.h"
#include "pie.h"
#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef enum {
  between,
  foundpie,
  inpie,
  foundchild,
  inchild,
} states;

typedef enum {
  foundspace,
  foundopen,  // means {
  foundclose, // means }
  foundletter,
  foundhash, // means #
} events;

states fsm(states currentstate, events event) {
  switch (currentstate) {
  case between:
    if (event == foundletter) {
      return foundpie;
    } else if (event == foundhash) {
      return foundchild;
    }
    break;
  case foundpie:
    if (event == foundopen) {
      return inpie;
    } else if (event == foundclose) {
      return between;
    }
    break;
  case inpie:
    if (event == foundclose) {
      return between;
    }
    break;
  case foundchild:
    if (event == foundopen) {
      return inchild;
    } else if (event == foundclose) {
      return between;
    }
    break;
  case inchild:
    if (event == foundclose) {
      return between;
    }
    break;
  }
  return currentstate;
}

static char *trim_ws(char *str) {
  while (*str && isspace((unsigned char)*str))
    str++;

  size_t len = strlen(str);
  while (len > 0 && isspace((unsigned char)str[len - 1])) {
    str[--len] = '\0';
  }
  return str;
}

static void to_lower_str(char *str) {
  for (size_t i = 0; str[i] != '\0'; i++) {
    str[i] = (char)tolower((unsigned char)str[i]);
  }
}

static bool parse_color(const char *val, struct css_color *out) {
  if (!val || !out)
    return false;

  if (val[0] == '#') {
    size_t len = strlen(val + 1);
    unsigned int r = 0, g = 0, b = 0, a = 255;
    if (len == 6 && sscanf(val + 1, "%02x%02x%02x", &r, &g, &b) == 3) {
      out->r = r / 255.0;
      out->g = g / 255.0;
      out->b = b / 255.0;
      out->a = 1.0;
      return true;
    } else if (len == 8 &&
               sscanf(val + 1, "%02x%02x%02x%02x", &r, &g, &b, &a) == 4) {
      out->r = r / 255.0;
      out->g = g / 255.0;
      out->b = b / 255.0;
      out->a = a / 255.0;
      return true;
    }
    return false;
  }

  double r = 0, g = 0, b = 0, a = 1.0;
  if (sscanf(val, "rgba(%lf , %lf , %lf , %lf)", &r, &g, &b, &a) == 4) {
    out->r = r / 255.0;
    out->g = g / 255.0;
    out->b = b / 255.0;
    out->a = a;
    return true;
  }
  if (sscanf(val, "rgb(%lf , %lf , %lf)", &r, &g, &b) == 3) {
    out->r = r / 255.0;
    out->g = g / 255.0;
    out->b = b / 255.0;
    out->a = 1.0;
    return true;
  }
  return false;
}

static void css_set_defaults(struct pie_style *pie) {
  pie->layout = PIE_LAYOUT_PIE;
  pie->shape = SLICE_SHAPE_PILL;
  pie->size = 400;
  pie->scale = 1.0;
  pie->inner_radius = 40.0;
  pie->outer_radius = 160.0;
  pie->flick_radius = 190.0;
  pie->gap = 4.0;
  pie->item_width = 84.0;
  pie->item_height = 44.0;
  pie->font_size = 13.0;
  pie->font_family = strdup("Sans");
  pie->text_color = (struct css_color){0.80, 0.84, 0.96, 1.0};

  pie->center.bg_color = (struct css_color){0.12, 0.12, 0.18, 0.90};
  pie->center.border_color = (struct css_color){0.27, 0.28, 0.35, 1.0};
  pie->center.border_width = 2.0;
  pie->center.scale = 1.0;

  pie->slice_base.bg_color = (struct css_color){0.12, 0.12, 0.18, 0.85};
  pie->slice_base.border_color = (struct css_color){0.35, 0.36, 0.44, 0.85};
  pie->slice_base.glow_color = (struct css_color){0.54, 0.71, 0.98, 0.0};
  pie->slice_base.text_color = pie->text_color;
  pie->slice_base.border_width = 1.5;
  pie->slice_base.border_radius = 12.0;
  pie->slice_base.scale = 1.0;
  pie->slice_base.glow_radius = 0.0;
  pie->slice_base.transition_ms = 150.0;
  pie->slice_base.font_size = pie->font_size;

  pie->slice_hover = pie->slice_base;
  pie->slice_hover.bg_color = (struct css_color){0.19, 0.20, 0.27, 0.95};
  pie->slice_hover.border_color = (struct css_color){0.54, 0.71, 0.98, 1.0};
  pie->slice_hover.glow_color = (struct css_color){0.54, 0.71, 0.98, 0.60};
  pie->slice_hover.border_width = 2.5;
  pie->slice_hover.scale = 1.12;
  pie->slice_hover.glow_radius = 18.0;
}

static struct slice_style *select_target(struct pie_style *pie,
                                         struct pie_content *menu,
                                         char *selector, bool is_child,
                                         bool *is_global) {
  *is_global = false;
  selector = trim_ws(selector);

  bool is_hover = false;
  char *colon = strchr(selector, ':');
  if (colon != NULL) {
    *colon = '\0';
    char *pseudo = trim_ws(colon + 1);
    to_lower_str(pseudo);
    if (strcmp(pseudo, "hover") == 0) {
      is_hover = true;
    }
    selector = trim_ws(selector);
  }

  if (!is_child) {
    to_lower_str(selector);
    if (strcmp(selector, "pie") == 0 && !is_hover) {
      *is_global = true;
      return NULL;
    } else if (strcmp(selector, "center") == 0) {
      return &pie->center;
    } else if (strcmp(selector, "slice") == 0) {
      return is_hover ? &pie->slice_hover : &pie->slice_base;
    }
    return NULL;
  }

  if (menu == NULL)
    return NULL;

  for (int i = 0; i < menu->slice_count && i < CSS_MAX_SLICES; i++) {
    if (menu->slices[i].name && strcasecmp(menu->slices[i].name, selector) == 0) {
      struct slice_style **slot =
          is_hover ? &pie->children_hover[i] : &pie->children[i];
      if (*slot == NULL) {
        *slot = calloc(1, sizeof(struct slice_style));
        if (*slot) {
          (*slot)->name = strdup(menu->slices[i].name);
        }
      }
      return *slot;
    }
  }
  return NULL;
}

static void apply_property(struct pie_style *pie, bool is_global,
                           struct slice_style *target, char *prop, char *val) {
  prop = trim_ws(prop);
  val = trim_ws(val);
  to_lower_str(prop);

  if (is_global) {
    if (strcmp(prop, "layout") == 0) {
      to_lower_str(val);
      if (strcmp(val, "ring") == 0)
        pie->layout = PIE_LAYOUT_RING;
      else if (strcmp(val, "pie") == 0)
        pie->layout = PIE_LAYOUT_PIE;
    } else if (strcmp(prop, "slice-shape") == 0) {
      to_lower_str(val);
      if (strcmp(val, "square") == 0)
        pie->shape = SLICE_SHAPE_SQUARE;
      else if (strcmp(val, "circle") == 0)
        pie->shape = SLICE_SHAPE_CIRCLE;
      else if (strcmp(val, "pill") == 0)
        pie->shape = SLICE_SHAPE_PILL;
    } else if (strcmp(prop, "inner-radius") == 0) {
      pie->inner_radius = strtod(val, NULL);
    } else if (strcmp(prop, "outer-radius") == 0) {
      pie->outer_radius = strtod(val, NULL);
    } else if (strcmp(prop, "flick-radius") == 0) {
      pie->flick_radius = strtod(val, NULL);
    } else if (strcmp(prop, "gap") == 0) {
      pie->gap = strtod(val, NULL);
    } else if (strcmp(prop, "item-width") == 0) {
      pie->item_width = strtod(val, NULL);
    } else if (strcmp(prop, "item-height") == 0) {
      pie->item_height = strtod(val, NULL);
    } else if (strcmp(prop, "font-size") == 0) {
      pie->font_size = strtod(val, NULL);
    } else if (strcmp(prop, "font-family") == 0) {
      free(pie->font_family);
      pie->font_family = strdup(val);
    } else if (strcmp(prop, "shader") == 0) {
      free(pie->shader);
      pie->shader = strdup(val);
    } else if (strcmp(prop, "color") == 0) {
      parse_color(val, &pie->text_color);
    } else if (strcmp(prop, "size") == 0) {
      int s = (int)strtol(val, NULL, 10);
      if (s > 0)
        pie->size = s;
    } else if (strcmp(prop, "scale") == 0) {
      double sc = strtod(val, NULL);
      if (sc > 0.0)
        pie->scale = sc;
    }
    return;
  }

  if (target == NULL)
    return;

  if (strcmp(prop, "background-color") == 0) {
    if (parse_color(val, &target->bg_color))
      target->set_mask |= CSS_PROP_BG_COLOR;
  } else if (strcmp(prop, "border-color") == 0) {
    if (parse_color(val, &target->border_color))
      target->set_mask |= CSS_PROP_BORDER_COLOR;
  } else if (strcmp(prop, "glow-color") == 0) {
    if (parse_color(val, &target->glow_color))
      target->set_mask |= CSS_PROP_GLOW_COLOR;
  } else if (strcmp(prop, "color") == 0) {
    if (parse_color(val, &target->text_color))
      target->set_mask |= CSS_PROP_TEXT_COLOR;
  } else if (strcmp(prop, "border-width") == 0) {
    target->border_width = strtod(val, NULL);
    target->set_mask |= CSS_PROP_BORDER_WIDTH;
  } else if (strcmp(prop, "border-radius") == 0) {
    target->border_radius = strtod(val, NULL);
    target->set_mask |= CSS_PROP_BORDER_RAD;
  } else if (strcmp(prop, "scale") == 0) {
    target->scale = strtod(val, NULL);
    target->set_mask |= CSS_PROP_SCALE;
  } else if (strcmp(prop, "glow-radius") == 0) {
    target->glow_radius = strtod(val, NULL);
    target->set_mask |= CSS_PROP_GLOW_RADIUS;
  } else if (strcmp(prop, "transition") == 0) {
    target->transition_ms = strtod(val, NULL);
    target->set_mask |= CSS_PROP_TRANSITION;
  } else if (strcmp(prop, "font-size") == 0) {
    target->font_size = strtod(val, NULL);
    target->set_mask |= CSS_PROP_FONT_SIZE;
  }
}

void readstyle(struct pie_style *pie, struct pie_content *pie_contents) {
  if (!pie)
    return;

  freeStyle(pie);
  css_set_defaults(pie);

  const char *home = getenv("HOME");
  if (home == NULL || home[0] == '\0') {
    fprintf(stderr, "[css] HOME environment variable is not set, using defaults\n");
    return;
  }

  char path[512];
  snprintf(path, sizeof(path), "%s/.config/mypie/style.css", home);
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) {
    perror("[css] style.css not found, using defaults");
    return;
  }
  if (fseek(fp, 0, SEEK_END) != 0) {
    perror("fseek failed");
    fclose(fp);
    return;
  }
  long file_size = ftell(fp);
  if (file_size <= 0) {
    fclose(fp);
    return;
  }
  fseek(fp, 0, SEEK_SET);
  char *buff = malloc((size_t)file_size + 1);
  if (buff == NULL) {
    perror("buff allocation for file failed");
    fclose(fp);
    return;
  }
  if (fread(buff, 1, (size_t)file_size, fp) < (size_t)file_size) {
    free(buff);
    fclose(fp);
    fprintf(stderr, "[css] cant read full style.css, using defaults\n");
    return;
  }
  fclose(fp);
  buff[file_size] = '\0';

  long ptr = 0;
  states readstate = between;
  bool is_global = false;
  struct slice_style *target = NULL;

  while (ptr < file_size) {
    if (isspace((unsigned char)buff[ptr])) {
      ptr++;
      continue;
    }
    if (buff[ptr] == '/' && ptr + 1 < file_size && buff[ptr + 1] == '*') {
      ptr += 2;
      while (ptr + 1 < file_size &&
             !(buff[ptr] == '*' && buff[ptr + 1] == '/')) {
        ptr++;
      }
      ptr = (ptr + 1 < file_size) ? ptr + 2 : file_size;
      continue;
    }

    if (readstate == between) {
      if (buff[ptr] == '#') {
        ptr++;
        readstate = fsm(readstate, foundhash);
      } else {
        readstate = fsm(readstate, foundletter);
      }
    } else if (readstate == foundpie || readstate == foundchild) {
      long start = ptr;
      while (ptr < file_size && buff[ptr] != '{') {
        ptr++;
      }
      if (ptr >= file_size)
        break;

      buff[ptr] = '\0';
      target = select_target(pie, pie_contents, &buff[start],
                             readstate == foundchild, &is_global);
      ptr++;
      readstate = fsm(readstate, foundopen);
    } else if (readstate == inpie || readstate == inchild) {
      if (buff[ptr] == '}') {
        is_global = false;
        target = NULL;
        ptr++;
        readstate = fsm(readstate, foundclose);
        continue;
      }

      long prop_start = ptr;
      while (ptr < file_size && buff[ptr] != ':' && buff[ptr] != '}') {
        ptr++;
      }
      if (ptr >= file_size || buff[ptr] == '}') {
        is_global = false;
        target = NULL;
        if (ptr < file_size)
          ptr++;
        readstate = fsm(readstate, foundclose);
        continue;
      }
      buff[ptr] = '\0';
      ptr++;

      long val_start = ptr;
      while (ptr < file_size && buff[ptr] != ';' && buff[ptr] != '}') {
        ptr++;
      }
      char ended = (ptr < file_size) ? buff[ptr] : '\0';
      if (ptr < file_size) {
        buff[ptr] = '\0';
        ptr++;
      }

      apply_property(pie, is_global, target, &buff[prop_start],
                     &buff[val_start]);

      if (ended == '}') {
        is_global = false;
        target = NULL;
        readstate = fsm(readstate, foundclose);
      }
    }
  }

  free(buff);
}

void freeStyle(struct pie_style *pie) {
  if (!pie)
    return;

  free(pie->font_family);
  pie->font_family = NULL;
  free(pie->shader);
  pie->shader = NULL;

  for (int i = 0; i < CSS_MAX_SLICES; i++) {
    if (pie->children[i]) {
      free(pie->children[i]->name);
      free(pie->children[i]);
      pie->children[i] = NULL;
    }
    if (pie->children_hover[i]) {
      free(pie->children_hover[i]->name);
      free(pie->children_hover[i]);
      pie->children_hover[i] = NULL;
    }
  }
}
