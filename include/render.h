#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>
struct wl_display;
struct wl_surface;
struct pie_content;
struct pie_style;
struct pie_gpu; /* defined privately inside render.c */

struct pie_renderer {
  struct pie_gpu *gpu;
  int width;
  int height;
};

bool init_gpu_renderer(struct pie_renderer *render, struct wl_display *display,
                       struct wl_surface *surface, int width, int height);
void render_next_frame(struct pie_renderer *render,
                       const struct pie_content *menu,
                       const struct pie_style *style,
                       int hovered, float mouse_dx, float mouse_dy);
bool render_reload_shader(struct pie_renderer *render, const char *shader_spec);
void render_invalidate_labels(struct pie_renderer *render);
void render_resize(struct pie_renderer *render, int width, int height);
void render_reset_open_anim(struct pie_renderer *render);
void render_clear_frame(struct pie_renderer *render);
void render_cleanup(struct pie_renderer *render);

#endif
