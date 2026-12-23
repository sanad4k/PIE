#ifndef MYPIE_H
#define MYPIE_H

#include <stdbool.h>
#include <stdint.h>

/* Forward declarations: tells the compiler these structs exist without needing
 * to include their headers */
struct wl_display;
struct wl_registry;
struct wl_compositor;
struct wl_subcompositor;
struct wl_shm;
struct zwlr_layer_shell_v1;
struct wl_seat;
struct wl_pointer;
struct wl_surface;
struct wl_subsurface;
struct zwlr_layer_surface_v1;
struct wl_buffer;
struct wp_viewporter;
struct wp_viewport;

struct way_utils {
  struct wl_display *display;
  struct wl_registry *registry;
  struct wl_compositor *compositor;
  struct wl_subcompositor *subcompositor;
  struct wl_shm *shm;
  struct zwlr_layer_shell_v1 *layer_shell;
  struct wl_seat *seat;
  struct wl_pointer *pointer;
  struct wp_viewporter *viewporter;
  struct wp_viewport *viewport;

  /* Layer surface handles */
  struct wl_surface *parent_surface;
  struct wl_surface *sub_surface;
  struct wl_subsurface *subsurface;
  struct zwlr_layer_surface_v1 *layer_surface;
  struct wl_buffer *dummy_buffer;
  uint32_t width;
  uint32_t height;
  bool configured;
  bool is_open;
  bool positioned;
  bool just_entered;

  /* Cursor tracking */
  double cursor_x;
  double cursor_y;

  /* Pie state (relative to opening origin) */
  double origin_x;
  double origin_y;
  double global_origin_x;
  double global_origin_y;
  double mouse_dx;
  double mouse_dy;
  double inner_radius;
  int size;
  int slice_count;
  int hovered; /* -1 = center deadzone / none, else 0..slice_count-1 */

  /* Deferred click event */
  bool click_pending;
  uint32_t click_button;
};

#endif /* MYPIE_H */
