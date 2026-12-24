#define _GNU_SOURCE
#include "actions.h"
#include "css.h"
#include "ipc.h"
#include "mypie.h"
#include "pie.h"
#include "render.h"
#include "viewporter-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include <dirent.h>
#include <errno.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double get_ui_scale(const struct pie_style *style) {
  return (style && style->scale > 0.0) ? style->scale : 1.0;
}

static int calc_phys_size(const struct pie_style *style) {
  double sc = get_ui_scale(style);
  int base = (style && style->size > 0) ? style->size : 400;
  int phys = (int)lround((double)base * sc);
  return (phys > 0) ? phys : 400;
}

static void update_hover(struct way_utils *wl) {
  wl->mouse_dx = wl->cursor_x - wl->origin_x;
  wl->mouse_dy = wl->cursor_y - wl->origin_y;

  if (wl->slice_count <= 0) {
    wl->hovered = -1;
    return;
  }

  double dist = hypot(wl->mouse_dx, wl->mouse_dy);
  if (dist < wl->inner_radius) {
    wl->hovered = -1;
    return;
  }

  double angle = atan2(wl->mouse_dy, wl->mouse_dx) + (M_PI * 0.5);
  if (angle < 0.0)
    angle += 2.0 * M_PI;

  int idx = (int)(angle / ((2.0 * M_PI) / wl->slice_count));
  if (idx >= wl->slice_count)
    idx = wl->slice_count - 1;
  wl->hovered = idx;
}

/* -------------------------------------------------------------------------
 * Pointer (Mouse) Callbacks
 * ---------------------------------------------------------------------- */

static void pointer_handle_enter(void *data, struct wl_pointer *pointer,
                                 uint32_t serial, struct wl_surface *surface,
                                 wl_fixed_t sx, wl_fixed_t sy) {
  (void)pointer;
  (void)serial;
  struct way_utils *wl = (struct way_utils *)data;

  wl->cursor_x = wl_fixed_to_double(sx);
  wl->cursor_y = wl_fixed_to_double(sy);
  printf(">>> [mouse] ENTERED SURFACE at: (%.1f, %.1f) <<<\n", wl->cursor_x,
         wl->cursor_y);

  if (wl->is_open && !wl->positioned && surface == wl->parent_surface &&
      wl->subsurface) {
    int half = (wl->size > 0) ? (wl->size / 2) : 200;
    wl->origin_x = wl->cursor_x;
    wl->origin_y = wl->cursor_y;
    wl_subsurface_set_position(wl->subsurface, (int32_t)(wl->origin_x - half),
                               (int32_t)(wl->origin_y - half));
    wl_surface_commit(wl->parent_surface);
    wl->positioned = true;
    wl->just_entered = true;
    update_hover(wl);
  }
}

static void pointer_handle_leave(void *data, struct wl_pointer *pointer,
                                 uint32_t serial, struct wl_surface *surface) {
  (void)data;
  (void)pointer;
  (void)serial;
  (void)surface;
  printf("[mouse] Left surface\n");
}

static void pointer_handle_motion(void *data, struct wl_pointer *pointer,
                                  uint32_t time, wl_fixed_t sx, wl_fixed_t sy) {
  (void)pointer;
  (void)time;
  struct way_utils *wl = (struct way_utils *)data;

  wl->cursor_x = wl_fixed_to_double(sx);
  wl->cursor_y = wl_fixed_to_double(sy);
  if (wl->is_open && wl->positioned) {
    update_hover(wl);
  }
  printf("[mouse] Motion: (%.1f, %.1f) hover=%d\n", wl->cursor_x, wl->cursor_y,
         wl->hovered);
}

static void pointer_handle_button(void *data, struct wl_pointer *pointer,
                                  uint32_t serial, uint32_t time,
                                  uint32_t button, uint32_t state) {
  struct way_utils *wl = (struct way_utils *)data;
  (void)pointer;
  (void)serial;
  (void)time;

  if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
    printf("[mouse] Click: PRESSED (button %u, hover=%d)\n", button,
           wl->hovered);
    if (wl->is_open) {
      wl->click_pending = true;
      wl->click_button = button;
    }
  } else {
    printf("[mouse] Click: RELEASED (button %u)\n", button);
  }
}

static void pointer_handle_axis(void *data, struct wl_pointer *pointer,
                                uint32_t time, uint32_t axis,
                                wl_fixed_t value) {
  (void)data;
  (void)pointer;
  (void)time;
  (void)axis;
  (void)value;
}

static void pointer_handle_frame(void *data, struct wl_pointer *pointer) {
  (void)data;
  (void)pointer;
  // Groups pointer events per display frame
}

static void pointer_handle_axis_source(void *data, struct wl_pointer *pointer,
                                       uint32_t axis_source) {
  (void)data;
  (void)pointer;
  (void)axis_source;
}

static void pointer_handle_axis_stop(void *data, struct wl_pointer *pointer,
                                     uint32_t time, uint32_t axis) {
  (void)data;
  (void)pointer;
  (void)time;
  (void)axis;
}

static void pointer_handle_axis_discrete(void *data, struct wl_pointer *pointer,
                                         uint32_t axis, int32_t discrete) {
  (void)data;
  (void)pointer;
  (void)axis;
  (void)discrete;
}

static void pointer_handle_axis_value120(void *data, struct wl_pointer *pointer,
                                         uint32_t axis, int32_t value120) {
  (void)data;
  (void)pointer;
  (void)axis;
  (void)value120;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_handle_enter,
    .leave = pointer_handle_leave,
    .motion = pointer_handle_motion,
    .button = pointer_handle_button,
    .axis = pointer_handle_axis,
    .frame = pointer_handle_frame,
    .axis_source = pointer_handle_axis_source,
    .axis_stop = pointer_handle_axis_stop,
    .axis_discrete = pointer_handle_axis_discrete,
    .axis_value120 = pointer_handle_axis_value120,
};

/* -------------------------------------------------------------------------
 * Wayland Registry & Layer Shell Callbacks
 * ---------------------------------------------------------------------- */

static void registry_handler(void *data, struct wl_registry *registry,
                             uint32_t name, const char *interface,
                             uint32_t version) {
  struct way_utils *wl = (struct way_utils *)data;
  (void)version;

  if (strcmp(interface, "wl_compositor") == 0) {
    wl->compositor =
        wl_registry_bind(registry, name, &wl_compositor_interface, 4);
    printf("[wayland] Bound: wl_compositor (id %u)\n", name);
  } else if (strcmp(interface, "wl_subcompositor") == 0) {
    wl->subcompositor =
        wl_registry_bind(registry, name, &wl_subcompositor_interface, 1);
    printf("[wayland] Bound: wl_subcompositor (id %u)\n", name);
  } else if (strcmp(interface, "wl_shm") == 0) {
    wl->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    printf("[wayland] Bound: wl_shm (id %u)\n", name);
  } else if (strcmp(interface, "zwlr_layer_shell_v1") == 0) {
    wl->layer_shell =
        wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, 4);
    printf("[wayland] Bound: zwlr_layer_shell_v1 (id %u)\n", name);
  } else if (strcmp(interface, "wl_seat") == 0) {
    wl->seat = wl_registry_bind(registry, name, &wl_seat_interface, 7);
    printf("[wayland] Bound: wl_seat (id %u)\n", name);
  } else if (strcmp(interface, "wp_viewporter") == 0) {
    wl->viewporter =
        wl_registry_bind(registry, name, &wp_viewporter_interface, 1);
    printf("[wayland] Bound: wp_viewporter (id %u)\n", name);
  }
}

static void registry_remover(void *data, struct wl_registry *registry,
                             uint32_t name) {
  (void)data;
  (void)registry;
  (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_handler,
    .global_remove = registry_remover,
};

static void layer_surface_configure(void *data,
                                    struct zwlr_layer_surface_v1 *surface,
                                    uint32_t serial, uint32_t width,
                                    uint32_t height) {
  struct way_utils *wl = (struct way_utils *)data;
  wl->width = width;
  wl->height = height;

  zwlr_layer_surface_v1_ack_configure(surface, serial);
  wl->configured = true;
  printf("[wayland] Layer surface configured: %ux%u (serial %u)\n", width,
         height, serial);
}

static void layer_surface_closed(void *data,
                                 struct zwlr_layer_surface_v1 *surface) {
  (void)data;
  (void)surface;
  printf("[wayland] Layer surface closed by compositor\n");
}

static const struct zwlr_layer_surface_v1_listener layer_surface_listener = {
    .configure = layer_surface_configure,
    .closed = layer_surface_closed,
};

/* -------------------------------------------------------------------------
 * Shared Memory Fullscreen Transparent Buffer Allocator
 * ---------------------------------------------------------------------- */

static struct wl_buffer *create_transparent_buffer(struct wl_shm *shm,
                                                   int width, int height) {
  int stride = width * 4;
  int size = stride * height;

  int fd = memfd_create("mypie-net", MFD_CLOEXEC);
  if (fd < 0) {
    perror("[wayland] memfd_create failed");
    return NULL;
  }
  if (ftruncate(fd, size) < 0) {
    perror("[wayland] ftruncate failed");
    close(fd);
    return NULL;
  }

  struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
  struct wl_buffer *buf = wl_shm_pool_create_buffer(
      pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
  wl_shm_pool_destroy(pool);
  close(fd);

  return buf;
}

/* -------------------------------------------------------------------------
 * Initialization & Cleanup
 * ---------------------------------------------------------------------- */

static bool init_wayland(struct way_utils *wl) {
  wl->display = wl_display_connect(NULL);
  if (!wl->display) {
    fprintf(stderr, "[wayland] Error: Failed to connect to Wayland display.\n");
    return false;
  }
  printf("[wayland] Connected to Wayland display!\n");

  wl->registry = wl_display_get_registry(wl->display);
  if (!wl->registry) {
    fprintf(stderr, "[wayland] Error: Failed to get Wayland registry.\n");
    wl_display_disconnect(wl->display);
    return false;
  }

  wl_registry_add_listener(wl->registry, &registry_listener, wl);
  wl_display_roundtrip(wl->display);

  if (!wl->compositor || !wl->subcompositor || !wl->shm || !wl->layer_shell ||
      !wl->seat || !wl->viewporter) {
    fprintf(
        stderr,
        "[wayland] Error: Missing one or more required Wayland protocols:\n");
    fprintf(stderr, "  compositor:    %s\n", wl->compositor ? "OK" : "MISSING");
    fprintf(stderr, "  subcompositor: %s\n",
            wl->subcompositor ? "OK" : "MISSING");
    fprintf(stderr, "  shm:           %s\n", wl->shm ? "OK" : "MISSING");
    fprintf(stderr, "  layer_shell:   %s\n",
            wl->layer_shell ? "OK" : "MISSING");
    fprintf(stderr, "  seat:          %s\n", wl->seat ? "OK" : "MISSING");
    fprintf(stderr, "  viewporter:   %s\n", wl->viewporter ? "OK" : "MISSING");
    return false;
  }

  wl->pointer = wl_seat_get_pointer(wl->seat);
  if (wl->pointer) {
    wl_pointer_add_listener(wl->pointer, &pointer_listener, wl);
    printf("[wayland] Bound: mouse pointer device.\n");
  }

  printf("[wayland] Success: All Wayland interfaces acquired!\n");
  return true;
}

static bool init_layer_surface(struct way_utils *wl) {
  wl->parent_surface = wl_compositor_create_surface(wl->compositor);
  if (!wl->parent_surface) {
    fprintf(stderr, "[wayland] Failed to create parent surface\n");
    return false;
  }

  wl->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
      wl->layer_shell, wl->parent_surface, NULL,
      ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "mypie");
  if (!wl->layer_surface) {
    fprintf(stderr, "[wayland] Failed to create layer surface\n");
    return false;
  }

  uint32_t anchors =
      ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
      ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;

  zwlr_layer_surface_v1_set_anchor(wl->layer_surface, anchors);
  zwlr_layer_surface_v1_set_size(wl->layer_surface, 0, 0);
  zwlr_layer_surface_v1_set_exclusive_zone(wl->layer_surface, -1);
  zwlr_layer_surface_v1_set_keyboard_interactivity(
      wl->layer_surface, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);

  zwlr_layer_surface_v1_add_listener(wl->layer_surface, &layer_surface_listener,
                                     wl);
  wl_surface_commit(wl->parent_surface);
  wl_display_roundtrip(wl->display);
  wl->viewport = wp_viewporter_get_viewport(wl->viewporter, wl->parent_surface);
  if (!wl->viewport) {
    fprintf(stderr, "[wayland] Failed to create viewport\n");
    return false;
  }
  wp_viewport_set_destination(wl->viewport, wl->width, wl->height);

  // Create a 1x1 (4-byte) transparent buffer; wp_viewport scales it to
  // fullscreen
  wl->dummy_buffer = create_transparent_buffer(wl->shm, 1, 1);
  if (!wl->dummy_buffer) {
    fprintf(stderr, "[wayland] Failed to create transparent buffer\n");
    return false;
  }

  printf("[wayland] Fullscreen layer net initialized (1x1 -> %ux%u via "
         "viewporter)!\n",
         wl->width, wl->height);
  return true;
}

static bool init_subsurface(struct way_utils *wl) {
  wl->sub_surface = wl_compositor_create_surface(wl->compositor);
  if (!wl->sub_surface) {
    fprintf(stderr, "[wayland] Failed to create sub_surface\n");
    return false;
  }

  wl->subsurface = wl_subcompositor_get_subsurface(
      wl->subcompositor, wl->sub_surface, wl->parent_surface);
  if (!wl->subsurface) {
    fprintf(stderr, "[wayland] Failed to create wl_subsurface\n");
    return false;
  }

  wl_subsurface_set_desync(wl->subsurface);

  struct wl_region *empty = wl_compositor_create_region(wl->compositor);
  wl_surface_set_input_region(wl->sub_surface, empty);
  wl_region_destroy(empty);

  printf("[wayland] Child subsurface (400x400) initialized!\n");
  return true;
}

static void cleanup_wayland(struct way_utils *wl) {
  if (wl->dummy_buffer)
    wl_buffer_destroy(wl->dummy_buffer);
  if (wl->pointer)
    wl_pointer_destroy(wl->pointer);
  if (wl->subsurface)
    wl_subsurface_destroy(wl->subsurface);
  if (wl->sub_surface)
    wl_surface_destroy(wl->sub_surface);
  if (wl->viewport)
    wp_viewport_destroy(wl->viewport);
  if (wl->layer_surface)
    zwlr_layer_surface_v1_destroy(wl->layer_surface);
  if (wl->parent_surface)
    wl_surface_destroy(wl->parent_surface);
  if (wl->viewporter)
    wp_viewporter_destroy(wl->viewporter);
  if (wl->layer_shell)
    zwlr_layer_shell_v1_destroy(wl->layer_shell);
  if (wl->seat)
    wl_seat_destroy(wl->seat);
  if (wl->shm)
    wl_shm_destroy(wl->shm);
  if (wl->subcompositor)
    wl_subcompositor_destroy(wl->subcompositor);
  if (wl->compositor)
    wl_compositor_destroy(wl->compositor);
  if (wl->registry)
    wl_registry_destroy(wl->registry);
  if (wl->display)
    wl_display_disconnect(wl->display);
  printf("[wayland] Cleaned up all Wayland resources.\n");
}

/* -------------------------------------------------------------------------
 * Main Entry Point
 * ---------------------------------------------------------------------- */

static void hide_pie(struct way_utils *wl, struct pie_renderer *renderer,
                     int tfd, const struct itimerspec *disarm) {
  wl->is_open = false;
  wl->positioned = false;
  wl->just_entered = false;
  wl->hovered = -1;
  wl->click_pending = false;

  if (timerfd_settime(tfd, 0, disarm, NULL) == -1) {
    perror("error while disarming timer fd");
  }
  render_clear_frame(renderer);
  printf(">>> HIDING NET: Unmapping parent layer surface...\n");
  wl_surface_attach(wl->parent_surface, NULL, 0, 0);
  wl_surface_commit(wl->parent_surface);
  wl_display_flush(wl->display);
}

static void save_active_shader(const char *name) {
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0' || !name)
    return;
  char path[512];
  snprintf(path, sizeof(path), "%s/.config/mypie/active-shader", home);
  FILE *fp = fopen(path, "w");
  if (!fp)
    return;
  fprintf(fp, "%s\n", name);
  fclose(fp);
}

static bool load_active_shader(char *out, size_t out_sz) {
  out[0] = '\0';
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0')
    return false;
  char path[512];
  snprintf(path, sizeof(path), "%s/.config/mypie/active-shader", home);
  FILE *fp = fopen(path, "r");
  if (!fp)
    return false;
  if (!fgets(out, (int)out_sz, fp)) {
    fclose(fp);
    out[0] = '\0';
    return false;
  }
  fclose(fp);
  size_t len = strlen(out);
  while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r' ||
                     out[len - 1] == ' ' || out[len - 1] == '\t')) {
    out[--len] = '\0';
  }
  return len > 0;
}

static int list_shaders(void) {
  printf("default\n");
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0')
    return 0;
  char dirpath[512];
  snprintf(dirpath, sizeof(dirpath), "%s/.config/mypie/themes", home);
  DIR *dir = opendir(dirpath);
  if (!dir)
    return 0;
  struct dirent *ent;
  while ((ent = readdir(dir)) != NULL) {
    size_t len = strlen(ent->d_name);
    if (len > 5 && strcasecmp(ent->d_name + len - 5, ".frag") == 0) {
      printf("%.*s\n", (int)(len - 5), ent->d_name);
    }
  }
  closedir(dir);
  return 0;
}

static volatile sig_atomic_t running = 1;

static void handle_signal(int sig) {
  (void)sig;
  running = 0;
}

int main(int argc, char *argv[]) {
  if (argc > 1) {
    if (strcmp(argv[1], "--quit") == 0) {
      return send_ipc_command('Q');
    } else if (strcmp(argv[1], "--toggle") == 0) {
      return send_ipc_command('T');
    } else if (strcmp(argv[1], "--reload") == 0) {
      return send_ipc_command('R');
    } else if (strcmp(argv[1], "--list-shaders") == 0) {
      return list_shaders();
    } else if (strcmp(argv[1], "--shader") == 0) {
      if (argc < 3 || argv[2][0] == '\0') {
        fprintf(stderr, "Usage: mypie --shader <name|path|default>\n");
        return 1;
      }
      if (send_ipc_shader(argv[2]) != 0) {
        fprintf(stderr, "mypie daemon is not running\n");
        return 1;
      }
      return 0;
    } else if (strcmp(argv[1], "--reset") == 0) {
      send_ipc_command('Q');
      struct timespec ts = {.tv_sec = 0, .tv_nsec = 50000000};
      nanosleep(&ts, NULL);
    } else {
      printf("Unknown argument: %s\n", argv[1]);
      printf("Usage: mypie [--toggle | --reload | --shader <name> | "
             "--list-shaders | --quit | --reset]\n");
      return 1;
    }
  }
  if (isdaemonactive()) {
    printf("mypie daemon is already running!\n");
    return 0;
  }
  // main struct containing info on the pie menuconf
  struct pie_content pie = {0};
  struct pie_style pieStyle = {0};
  readConfig(&pie);
  readstyle(&pieStyle, &pie);
  if (keybinder(pie.keybind) == -1) {
    printf("keybinder failed\n");
    return -1;
  }
  struct pie_renderer renderer = {0};

  struct pie_content *active_menu = &pie;
  struct way_utils wl = {0};
  double ui_scale = get_ui_scale(&pieStyle);
  int phys_size = calc_phys_size(&pieStyle);
  wl.inner_radius = pieStyle.inner_radius * ui_scale;
  wl.size = phys_size;
  wl.slice_count = active_menu->slice_count;
  wl.hovered = -1;
  if (!init_wayland(&wl)) {
    return 1;
  }
  if (!init_layer_surface(&wl)) {
    cleanup_wayland(&wl);
    return 1;
  }
  if (!init_subsurface(&wl)) {
    cleanup_wayland(&wl);
    return 1;
  }
  struct itimerspec ts = {.it_value = {.tv_sec = 0, .tv_nsec = 16666666},
                          .it_interval = {.tv_sec = 0, .tv_nsec = 16666666}};
  struct itimerspec disarm = {0};
  int server_fd = init_ipc_server();
  if (server_fd < 0) {
    cleanup_wayland(&wl);
    return 1;
  }
  // creating timer fd
  int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);

  if (tfd == -1) {
    perror("timerfd_create");
    return 1;
  }
  int wayland_fd = wl_display_get_fd(wl.display);
  if (wayland_fd == -1) {
    perror("getting display failed ");
    return 1;
  }

  if (init_gpu_renderer(&renderer, wl.display, wl.sub_surface, phys_size,
                        phys_size) == false) {
    render_cleanup(&renderer);
    return 1;
  }
  char active_shader[256] = {0};
  if (load_active_shader(active_shader, sizeof(active_shader))) {
    render_reload_shader(&renderer, active_shader);
  } else if (pieStyle.shader && pieStyle.shader[0] != '\0') {
    render_reload_shader(&renderer, pieStyle.shader);
  }

  struct pollfd fds[3];
  fds[0].fd = server_fd;
  fds[0].events = POLLIN;

  fds[1].fd = wayland_fd;
  fds[1].events = POLLIN | POLLERR | POLLHUP;

  fds[2].fd = tfd;
  fds[2].events = POLLIN;
  // making / registering  subsurface
  struct sigaction sa = {0};
  sa.sa_handler = handle_signal;
  sigaction(SIGINT, &sa, NULL);
  sigaction(SIGTERM, &sa, NULL);

  while (running) {
    printf("Daemon sleeping in poll() at 0%% CPU...\n");

    while (wl_display_prepare_read(wl.display) != 0) {
      if (wl_display_dispatch_pending(wl.display) < 0) {
        fprintf(stderr, "[wayland] Display dispatch failed\n");
        running = 0;
        break;
      }
    }
    if (!running) {
      wl_display_cancel_read(wl.display);
      break;
    }

    fds[1].events = POLLIN | POLLERR | POLLHUP;
    if (wl_display_flush(wl.display) < 0 && errno == EAGAIN) {
      fds[1].events |= POLLOUT;
    }

    int ret = poll(fds, 3, -1);
    if (ret < 0) {
      wl_display_cancel_read(wl.display);
      if (errno == EINTR)
        break;
      perror("poll failed");
      break;
    }

    if (fds[1].revents & POLLIN) {
      if (wl_display_read_events(wl.display) < 0) {
        fprintf(stderr, "[wayland] Failed to read Wayland events\n");
        break;
      }
    } else {
      wl_display_cancel_read(wl.display);
    }

    if (wl_display_dispatch_pending(wl.display) < 0) {
      fprintf(stderr, "[wayland] Display disconnected\n");
      break;
    }

    if (fds[1].revents & (POLLERR | POLLHUP)) {
      fprintf(stderr, "[wayland] Connection error or hangup\n");
      break;
    }

    if (wl.just_entered && wl.is_open && wl.positioned) {
      wl.just_entered = false;
      render_reset_open_anim(&renderer);
      render_next_frame(&renderer, active_menu, &pieStyle, wl.hovered,
                        (float)wl.mouse_dx, (float)wl.mouse_dy);
      wl_display_flush(wl.display);
    }

    if (wl.click_pending && wl.is_open) {
      uint32_t btn = wl.click_button;
      wl.click_pending = false;

      if (btn == BTN_RIGHT || wl.hovered < 0 ||
          wl.hovered >= active_menu->slice_count) {
        active_menu = &pie;
        wl.slice_count = active_menu->slice_count;
        hide_pie(&wl, &renderer, tfd, &disarm);
      } else if (btn == BTN_LEFT) {
        struct slice *sl = &active_menu->slices[wl.hovered];
        printf(">>> SELECTED SLICE [%d]: %s <<<\n", wl.hovered,
               sl->name ? sl->name : "(unnamed)");
        if (sl->childpie != NULL) {
          active_menu = sl->childpie;
          wl.slice_count = active_menu->slice_count;
          update_hover(&wl);
          if (wl.positioned) {
            render_next_frame(&renderer, active_menu, &pieStyle, wl.hovered,
                              (float)wl.mouse_dx, (float)wl.mouse_dy);
            wl_display_flush(wl.display);
          }
        } else if (sl->exec != NULL) {
          char *exec_copy = strdup(sl->exec);
          int ox = (int)wl.global_origin_x;
          int oy = (int)wl.global_origin_y;
          active_menu = &pie;
          wl.slice_count = active_menu->slice_count;
          hide_pie(&wl, &renderer, tfd, &disarm);
          if (exec_copy) {
            run_exec_cmd_at(exec_copy, ox, oy);
            free(exec_copy);
          }
        } else if (sl->shortcut != NULL) {
          printf("[action] Sending shortcut: %s\n", sl->shortcut);
          active_menu = &pie;
          wl.slice_count = active_menu->slice_count;
          hide_pie(&wl, &renderer, tfd, &disarm);
          run_shortcut_cmd(sl->shortcut);
        } else {
          active_menu = &pie;
          wl.slice_count = active_menu->slice_count;
          hide_pie(&wl, &renderer, tfd, &disarm);
        }
      }
    }

    // Event 1: IPC socket command arrived (e.g. `mypie --toggle`)
    if (fds[0].revents & POLLIN) {
      char cmd = 0;
      char cmd_arg[256] = {0};
      if (read_ipc_command(server_fd, &cmd, cmd_arg, sizeof(cmd_arg)) == 0) {
        printf(">>> RECEIVED COMMAND: '%c' <<<\n", cmd);
        if (cmd == 'T') {
          if (!wl.is_open) {
            wl.is_open = true;
            active_menu = &pie;
            wl.slice_count = active_menu->slice_count;
            wl.inner_radius = pieStyle.inner_radius * get_ui_scale(&pieStyle);
            wl.size = calc_phys_size(&pieStyle);
            render_resize(&renderer, wl.size, wl.size);
            wl.positioned = false;
            wl.just_entered = false;
            wl.hovered = -1;
            wl.click_pending = false;
            wl.global_origin_x = -1.0;
            wl.global_origin_y = -1.0;
            if (hyprland_get_cursorpos(&wl.global_origin_x,
                                       &wl.global_origin_y)) {
              int half = (wl.size > 0) ? (wl.size / 2) : 200;
              wl.origin_x = wl.global_origin_x;
              wl.origin_y = wl.global_origin_y;
              wl.cursor_x = wl.origin_x;
              wl.cursor_y = wl.origin_y;
              wl_subsurface_set_position(wl.subsurface,
                                         (int32_t)(wl.origin_x - half),
                                         (int32_t)(wl.origin_y - half));
              wl.positioned = true;
              update_hover(&wl);
            }
            render_clear_frame(&renderer);

            if ((timerfd_settime(tfd, 0, &ts, NULL)) == -1) {
              perror("error while setting timer fd");
              break;
            }
            printf(">>> SHOWING NET: Remapping layer surface...\n");
            wl.configured = false;
            wl_surface_commit(wl.parent_surface);

            struct pollfd wl_pfd = {.fd = wayland_fd, .events = POLLIN};
            for (int tries = 0; !wl.configured && tries < 20; tries++) {
              while (wl_display_prepare_read(wl.display) != 0) {
                wl_display_dispatch_pending(wl.display);
              }
              if (wl.configured) {
                wl_display_cancel_read(wl.display);
                break;
              }
              wl_display_flush(wl.display);
              int wret = poll(&wl_pfd, 1, 25);
              if (wret > 0 && (wl_pfd.revents & POLLIN)) {
                wl_display_read_events(wl.display);
                wl_display_dispatch_pending(wl.display);
              } else {
                wl_display_cancel_read(wl.display);
                if (wret < 0 && errno != EINTR)
                  break;
              }
            }

            if (wl.width > 0 && wl.height > 0) {
              wp_viewport_set_destination(wl.viewport, wl.width, wl.height);
            }
            wl_surface_attach(wl.parent_surface, wl.dummy_buffer, 0, 0);
            wl_surface_damage_buffer(wl.parent_surface, 0, 0, 1, 1);
            wl_surface_commit(wl.parent_surface);

            if (wl.positioned) {
              render_reset_open_anim(&renderer);
              render_next_frame(&renderer, active_menu, &pieStyle, wl.hovered,
                                (float)wl.mouse_dx, (float)wl.mouse_dy);
            }
            wl_display_flush(wl.display);
          } else {
            active_menu = &pie;
            wl.slice_count = active_menu->slice_count;
            hide_pie(&wl, &renderer, tfd, &disarm);
          }
        } else if (cmd == 'S') {
          printf(">>> SWITCHING SHADER: '%s' <<<\n", cmd_arg);
          if (render_reload_shader(&renderer, cmd_arg)) {
            save_active_shader(cmd_arg);
            if (wl.is_open && wl.positioned) {
              render_next_frame(&renderer, active_menu, &pieStyle, wl.hovered,
                                (float)wl.mouse_dx, (float)wl.mouse_dy);
              wl_display_flush(wl.display);
            }
          }
        } else if (cmd == 'R') {
          printf(">>> RELOADING CONFIG, STYLE & SHADER <<<\n");
          freeConfig(&pie);
          memset(&pie, 0, sizeof(pie));
          readConfig(&pie);
          readstyle(&pieStyle, &pie);
          active_menu = &pie;
          wl.inner_radius = pieStyle.inner_radius * get_ui_scale(&pieStyle);
          wl.size = calc_phys_size(&pieStyle);
          render_resize(&renderer, wl.size, wl.size);
          wl.slice_count = active_menu->slice_count;
          wl.hovered = -1;
          if (load_active_shader(active_shader, sizeof(active_shader))) {
            render_reload_shader(&renderer, active_shader);
          } else {
            render_reload_shader(&renderer, pieStyle.shader);
          }
          render_invalidate_labels(&renderer);
          if (wl.is_open && wl.positioned) {
            int half = (wl.size > 0) ? (wl.size / 2) : 200;
            wl_subsurface_set_position(wl.subsurface,
                                       (int32_t)(wl.origin_x - half),
                                       (int32_t)(wl.origin_y - half));
            wl_surface_commit(wl.parent_surface);
            update_hover(&wl);
            render_next_frame(&renderer, active_menu, &pieStyle, wl.hovered,
                              (float)wl.mouse_dx, (float)wl.mouse_dy);
            wl_display_flush(wl.display);
          }
        } else if (cmd == 'Q') {
          printf(">>> QUITTING DAEMON <<<\n");
          break;
        }
      }
    }

    if (fds[2].revents & POLLIN) {
      uint64_t expiration = 0;
      ssize_t s = read(tfd, &expiration, sizeof(expiration));
      if (s == sizeof(expiration)) {
        if (wl.is_open && wl.positioned) {
          render_next_frame(&renderer, active_menu, &pieStyle, wl.hovered,
                            (float)wl.mouse_dx, (float)wl.mouse_dy);
          wl_display_flush(wl.display);
        }
      } else if (s < 0) {
        perror("read timerfd");
      }
    }
  }

    key_unbinder(pie.keybind);
    close(server_fd);
    close(tfd);
    unlink(returnsocketpath());
    freeConfig(&pie);
    freeStyle(&pieStyle);
    render_cleanup(&renderer);
    cleanup_wayland(&wl);

    return 0;
  }
