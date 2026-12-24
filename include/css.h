#ifndef CSS_H
#define CSS_H

#include <stdint.h>
#define CSS_MAX_SLICES 15

struct pie_content;

/**
 * Overall layout mode set by `pie { layout: ...; }`
 */
enum pie_layout {
  PIE_LAYOUT_PIE = 0, /* Continuous donut wedges around center */
  PIE_LAYOUT_RING     /* Separate floating shapes arranged in a ring */
};

/**
 * Individual slice shape when `layout: ring` is active
 */
enum slice_shape {
  SLICE_SHAPE_SQUARE = 0,
  SLICE_SHAPE_CIRCLE,
  SLICE_SHAPE_PILL
};

/**
 * Bitmask flags tracking which properties a CSS block explicitly set,
 * so overrides (:hover or named slice rules) only replace declared fields.
 */
enum css_prop_flag {
  CSS_PROP_BG_COLOR = 1u << 0,
  CSS_PROP_BORDER_COLOR = 1u << 1,
  CSS_PROP_GLOW_COLOR = 1u << 2,
  CSS_PROP_TEXT_COLOR = 1u << 3,
  CSS_PROP_BORDER_WIDTH = 1u << 4,
  CSS_PROP_BORDER_RAD = 1u << 5,
  CSS_PROP_SCALE = 1u << 6,
  CSS_PROP_GLOW_RADIUS = 1u << 7,
  CSS_PROP_TRANSITION = 1u << 8,
  CSS_PROP_FONT_SIZE = 1u << 9
};

/**
 * Normalized RGBA color (0.0 - 1.0) ready for Cairo's cairo_set_source_rgba()
 */
struct css_color {
  double r;
  double g;
  double b;
  double a;
};

/**
 * Child style struct: visual + animation attributes for a single selector
 * (used for `center`, `slice`, `slice:hover`, and per-slice named overrides).
 */
struct slice_style {
  struct css_color bg_color;     /* background-color */
  struct css_color border_color; /* border-color */
  struct css_color glow_color;   /* glow-color (neon hover glow) */
  struct css_color text_color;   /* color (label text) */

  double border_width;  /* border-width (px) */
  double border_radius; /* border-radius (px, used for squares/pills) */
  double scale;         /* scale multiplier (1.0 normal, >1.0 on hover) */
  double glow_radius;   /* glow-radius (px spread/blur) */
  double transition_ms; /* transition duration (ms) for lerp animations */
  double font_size;     /* font-size (px) */

  char *name;        /* selector / slice name (NULL for defaults) */
  uint32_t set_mask; /* bitmask of css_prop_flag fields set in CSS */
};

/**
 * Main pie style struct: holds global `pie` geometry, default styles,
 * and per-slice child style pointers aligned by index with
 * pie_content.slices[].
 */
struct pie_style {
  /* Global `pie` properties */
  struct css_color text_color; /* default label color */
  double inner_radius;         /* deadzone radius (px) */
  double outer_radius;         /* outer wedge / ring orbit radius (px) */
  double flick_radius;         /* marking-menu instant-commit radius (px) */
  double gap;                  /* gap between continuous wedges (px) */
  double item_width;           /* box width for ring shapes (px) */
  double item_height;          /* box height for ring shapes (px) */
  double font_size;            /* default label font size (px) */
  double scale;                /* overall UI scale multiplier (default 1.0) */
  char *font_family;           /* font-family (e.g. "Sans", "JetBrainsMono") */
  char *shader;                /* optional external .frag shader filename/path */

  /* Base & hover style rules */
  struct slice_style center;      /* `center { ... }` hub style */
  struct slice_style slice_base;  /* `slice { ... }` default look */
  struct slice_style slice_hover; /* `slice:hover { ... }` default hover look */

  /* Per-slice overrides: malloc'd at index `i` matching
   * pie_content.slices[i].name */
  struct slice_style *children[CSS_MAX_SLICES];
  struct slice_style *children_hover[CSS_MAX_SLICES];

  enum pie_layout layout; /* pie | ring */
  enum slice_shape shape; /* square | circle | pill */
  int size;               /* square canvas side in px (default 400) */
};
struct pie_content;
void readstyle(struct pie_style *pie, struct pie_content *pie_contents);
void freeStyle(struct pie_style *pie);

#endif /* CSS_H */
