#define _GNU_SOURCE
#include "render.h"
#include "css.h"
#include "pie.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cairo.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#pragma GCC diagnostic pop

static double now_seconds(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static bool has_svg_ext(const char *path) {
  if (!path)
    return false;
  size_t len = strlen(path);
  return len >= 4 && strcasecmp(path + len - 4, ".svg") == 0;
}

struct pie_gpu {
  struct wl_egl_window *egl_window;
  EGLDisplay egl_display;
  EGLContext egl_context;
  EGLSurface egl_surface;
  GLuint program;
  GLuint vao;

  /* Uniform locations */
  GLint u_size;
  GLint u_inner_radius;
  GLint u_outer_radius;
  GLint u_gap;
  GLint u_slice_count;
  GLint u_mouse;
  GLint u_time;
  GLint u_open_scale;
  GLint u_hover_scale;
  GLint u_hover_amt;
  GLint u_center_bg;
  GLint u_center_border;
  GLint u_center_border_w;
  GLint u_slice_border_w;
  GLint u_hover_glow_r;
  GLint u_slice_bgs;
  GLint u_slice_borders;
  GLint u_hover_bgs;
  GLint u_hover_borders;
  GLint u_hover_glows;
  GLuint label_tex;
  GLint u_labels;

  /* Animation & menu cache state */
  float hover_amt[CSS_MAX_SLICES];
  double start_time_s;
  double open_time_s;
  double last_time_s;
  const struct pie_content *last_menu;
};
static const char *VERT_SRC =
    "#version 300 es\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "  vec2 pos[4] = vec2[4](\n"
    "    vec2(-1.0, -1.0),\n"
    "    vec2( 1.0, -1.0),\n"
    "    vec2(-1.0,  1.0),\n"
    "    vec2( 1.0,  1.0)\n"
    "  );\n"
    "  v_uv = vec2(pos[gl_VertexID].x, -pos[gl_VertexID].y);\n"
    "  gl_Position = vec4(pos[gl_VertexID], 0.0, 1.0);\n"
    "}\n";

static const char *FRAG_SRC =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 v_uv;\n"
    "out vec4 frag_color;\n"
    "uniform float u_size;\n"
    "uniform float u_inner_radius;\n"
    "uniform float u_outer_radius;\n"
    "uniform float u_gap;\n"
    "uniform int u_slice_count;\n"
    "uniform vec2 u_mouse;\n"
    "uniform float u_open_scale;\n"
    "uniform float u_hover_scale;\n"
    "uniform float u_hover_amt[15];\n"
    "uniform vec4 u_center_bg;\n"
    "uniform vec4 u_center_border;\n"
    "uniform float u_center_border_w;\n"
    "uniform float u_slice_border_w;\n"
    "uniform float u_hover_glow_r;\n"
    "uniform vec4 u_slice_bgs[15];\n"
    "uniform vec4 u_slice_borders[15];\n"
    "uniform vec4 u_hover_bgs[15];\n"
    "uniform vec4 u_hover_borders[15];\n"
    "uniform vec4 u_hover_glows[15];\n"
    "uniform sampler2D u_labels;\n"
    "const float TWO_PI = 6.28318530718;\n"
    "const float HALF_PI = 1.57079632679;\n"
    "void main() {\n"
    "  vec2 p = v_uv * (u_size * 0.5);\n"
    "  float open_s = max(u_open_scale, 0.05);\n"
    "  p /= open_s;\n"
    "  float d = length(p);\n"
    "  float a = atan(p.y, p.x) + HALF_PI;\n"
    "  if (a < 0.0) a += TWO_PI;\n"
    "  int count = max(u_slice_count, 1);\n"
    "  float expand = max(u_hover_scale - 1.0, 0.0);\n"
    "  float total_w = 0.0;\n"
    "  float any_h = 0.0;\n"
    "  for (int i = 0; i < 15; i++) {\n"
    "    if (i >= count) break;\n"
    "    total_w += 1.0 + u_hover_amt[i] * expand * 2.2;\n"
    "    any_h = max(any_h, u_hover_amt[i]);\n"
    "  }\n"
    "  float accum = 0.0;\n"
    "  int idx = 0;\n"
    "  float start_a = 0.0;\n"
    "  float end_a = TWO_PI;\n"
    "  for (int i = 0; i < 15; i++) {\n"
    "    if (i >= count) break;\n"
    "    float w = 1.0 + u_hover_amt[i] * expand * 2.2;\n"
    "    float s_a = (accum / total_w) * TWO_PI;\n"
    "    float e_a = ((accum + w) / total_w) * TWO_PI;\n"
    "    if ((a >= s_a && a < e_a) || i == count - 1) {\n"
    "      idx = i;\n"
    "      start_a = s_a;\n"
    "      end_a = e_a;\n"
    "      break;\n"
    "    }\n"
    "    accum += w;\n"
    "  }\n"
    "  float h = u_hover_amt[idx];\n"
    "  float tuck = (1.0 - h) * any_h * 10.0;\n"
    "  float outer_r = u_outer_radius + expand * 105.0 * h - tuck;\n"
    "  float local_a = a - start_a;\n"
    "  float slice_span = end_a - start_a;\n"
    "  float edge_px = min(local_a, slice_span - local_a) * d;\n"
    "  float half_gap = (count > 1) ? (u_gap * 0.5) : 0.0;\n"
    "  float in_outer = smoothstep(outer_r + 0.5, outer_r - 0.5, d);\n"
    "  float out_inner = smoothstep(u_inner_radius - 0.5, u_inner_radius + 0.5, d);\n"
    "  float in_gap = smoothstep(half_gap - 0.5, half_gap + 0.5, edge_px);\n"
    "  float slice_mask = in_outer * out_inner * in_gap;\n"
    "  vec4 out_col = vec4(0.0);\n"
    "  vec4 gcol = u_hover_glows[idx];\n"
    "  if (h > 0.005 && u_hover_glow_r > 0.0 && out_inner > 0.0 && in_gap > 0.0) {\n"
    "    float dist_out = max(d - outer_r, 0.0);\n"
    "    float glow = exp(-dist_out / max(u_hover_glow_r * 0.4, 1.0)) * gcol.a * h;\n"
    "    glow *= in_gap * out_inner;\n"
    "    out_col += vec4(gcol.rgb * glow, glow);\n"
    "  }\n"
    "  if (slice_mask > 0.0) {\n"
    "    vec4 bg = mix(u_slice_bgs[idx], u_hover_bgs[idx], h);\n"
    "    vec4 border = mix(u_slice_borders[idx], u_hover_borders[idx], h);\n"
    "    if (h > 0.005) {\n"
    "      float md = length(p - u_mouse);\n"
    "      float spot = exp(-md / 55.0) * 0.18 * h;\n"
    "      bg.rgb = mix(bg.rgb, vec3(1.0), spot);\n"
    "    }\n"
    "    float bw = max(u_slice_border_w, 1.0);\n"
    "    float near_r = min(d - u_inner_radius, outer_r - d);\n"
    "    float near_e = (count > 1) ? (edge_px - half_gap) : 999.0;\n"
    "    float edge_dist = min(near_r, near_e);\n"
    "    float border_mask = smoothstep(bw + 0.5, bw - 0.5, edge_dist);\n"
    "    vec4 col = mix(bg, border, border_mask);\n"
    "    float ca = col.a * slice_mask;\n"
    "    vec4 pm = vec4(col.rgb * ca, ca);\n"
    "    out_col = pm + out_col * (1.0 - pm.a);\n"
    "  }\n"
    "  float center_mask = smoothstep(u_inner_radius + 0.5, u_inner_radius - 0.5, d);\n"
    "  if (center_mask > 0.0) {\n"
    "    float cbw = max(u_center_border_w, 1.0);\n"
    "    float cborder = smoothstep(cbw + 0.5, cbw - 0.5, u_inner_radius - d);\n"
    "    vec4 ccol = mix(u_center_bg, u_center_border, cborder);\n"
    "    float ca = ccol.a * center_mask;\n"
    "    vec4 pm = vec4(ccol.rgb * ca, ca);\n"
    "    out_col = pm + out_col * (1.0 - pm.a);\n"
    "  }\n"
    "  vec2 tex_uv;\n"
    "  if (d < u_inner_radius) {\n"
    "    tex_uv = p / u_size + 0.5;\n"
    "  } else {\n"
    "    float orig_span = TWO_PI / float(count);\n"
    "    float orig_mid = (float(idx) + 0.5) * orig_span;\n"
    "    float new_mid = (start_a + end_a) * 0.5;\n"
    "    float src_a = orig_mid + (a - new_mid);\n"
    "    float orig_r = (u_inner_radius + u_outer_radius) * 0.5;\n"
    "    float new_r = (u_inner_radius + outer_r) * 0.5;\n"
    "    float src_r = d - (new_r - orig_r);\n"
    "    vec2 src_p = vec2(sin(src_a), -cos(src_a)) * src_r;\n"
    "    tex_uv = src_p / u_size + 0.5;\n"
    "  }\n"
    "  vec4 lbl = texture(u_labels, tex_uv);\n"
    "  lbl.rgb = lbl.bgr;\n"
    "  if (d >= u_inner_radius) lbl *= slice_mask;\n"
    "  out_col = lbl + out_col * (1.0 - lbl.a);\n"
    "  float open_alpha = clamp(u_open_scale * 2.2, 0.0, 1.0);\n"
    "  frag_color = out_col * open_alpha;\n"
    "}\n";
// returns 0 in case of error
static void cache_uniforms(struct pie_gpu *gpu) {
  gpu->u_size = glGetUniformLocation(gpu->program, "u_size");
  gpu->u_inner_radius = glGetUniformLocation(gpu->program, "u_inner_radius");
  gpu->u_outer_radius = glGetUniformLocation(gpu->program, "u_outer_radius");
  gpu->u_gap = glGetUniformLocation(gpu->program, "u_gap");
  gpu->u_slice_count = glGetUniformLocation(gpu->program, "u_slice_count");
  gpu->u_mouse = glGetUniformLocation(gpu->program, "u_mouse");
  gpu->u_time = glGetUniformLocation(gpu->program, "u_time");
  gpu->u_open_scale = glGetUniformLocation(gpu->program, "u_open_scale");
  gpu->u_hover_scale = glGetUniformLocation(gpu->program, "u_hover_scale");
  gpu->u_hover_amt = glGetUniformLocation(gpu->program, "u_hover_amt");
  gpu->u_center_bg = glGetUniformLocation(gpu->program, "u_center_bg");
  gpu->u_center_border = glGetUniformLocation(gpu->program, "u_center_border");
  gpu->u_center_border_w =
      glGetUniformLocation(gpu->program, "u_center_border_w");
  gpu->u_slice_border_w =
      glGetUniformLocation(gpu->program, "u_slice_border_w");
  gpu->u_hover_glow_r = glGetUniformLocation(gpu->program, "u_hover_glow_r");
  gpu->u_slice_bgs = glGetUniformLocation(gpu->program, "u_slice_bgs");
  gpu->u_slice_borders = glGetUniformLocation(gpu->program, "u_slice_borders");
  gpu->u_hover_bgs = glGetUniformLocation(gpu->program, "u_hover_bgs");
  gpu->u_hover_borders = glGetUniformLocation(gpu->program, "u_hover_borders");
  gpu->u_hover_glows = glGetUniformLocation(gpu->program, "u_hover_glows");
  gpu->u_labels = glGetUniformLocation(gpu->program, "u_labels");
}

static char *load_text_file(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp)
    return NULL;
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return NULL;
  }
  long sz = ftell(fp);
  if (sz <= 0) {
    fclose(fp);
    return NULL;
  }
  fseek(fp, 0, SEEK_SET);
  char *buf = malloc((size_t)sz + 1);
  if (!buf) {
    fclose(fp);
    return NULL;
  }
  size_t nread = fread(buf, 1, (size_t)sz, fp);
  fclose(fp);
  if (nread < (size_t)sz) {
    free(buf);
    return NULL;
  }
  buf[sz] = '\0';
  return buf;
}

static bool resolve_shader_path(const char *spec, char *out, size_t out_sz) {
  if (!spec || spec[0] == '\0')
    return false;
  if (spec[0] == '/') {
    snprintf(out, out_sz, "%s", spec);
    return true;
  }
  const char *home = getenv("HOME");
  if (!home || home[0] == '\0')
    return false;
  if (spec[0] == '~' && spec[1] == '/') {
    snprintf(out, out_sz, "%s/%s", home, spec + 2);
    return true;
  }
  size_t len = strlen(spec);
  bool has_ext = (len >= 5 && strcasecmp(spec + len - 5, ".frag") == 0);
  if (has_ext) {
    snprintf(out, out_sz, "%s/.config/mypie/themes/%s", home, spec);
  } else {
    snprintf(out, out_sz, "%s/.config/mypie/themes/%s.frag", home, spec);
  }
  return true;
}

static GLuint create_program(const char *vert_src, const char *frag_src);

bool render_reload_shader(struct pie_renderer *render,
                          const char *shader_spec) {
  if (!render || !render->gpu)
    return false;
  struct pie_gpu *gpu = render->gpu;

  eglMakeCurrent(gpu->egl_display, gpu->egl_surface, gpu->egl_surface,
                 gpu->egl_context);

  const char *src = FRAG_SRC;
  char *file_src = NULL;
  char path[512];

  if (shader_spec && shader_spec[0] != '\0' &&
      strcasecmp(shader_spec, "default") != 0) {
    if (resolve_shader_path(shader_spec, path, sizeof(path))) {
      file_src = load_text_file(path);
      if (file_src) {
        src = file_src;
        printf("[gpu] Loading custom shader: %s\n", path);
      } else {
        fprintf(stderr, "[gpu] Could not read shader '%s'\n", path);
        free(file_src);
        if (gpu->program != 0)
          return false;
      }
    } else {
      fprintf(stderr, "[gpu] Could not resolve shader path '%s'\n",
              shader_spec);
      if (gpu->program != 0)
        return false;
    }
  }

  GLuint new_prog = create_program(VERT_SRC, src);
  free(file_src);

  if (!new_prog) {
    fprintf(stderr, "[gpu] Shader compile failed%s\n",
            gpu->program ? ", keeping previous shader"
                         : ", falling back to built-in shader");
    if (gpu->program != 0)
      return false;
    new_prog = create_program(VERT_SRC, FRAG_SRC);
    if (!new_prog)
      return false;
  }

  if (gpu->program)
    glDeleteProgram(gpu->program);
  gpu->program = new_prog;
  cache_uniforms(gpu);
  return true;
}

void render_invalidate_labels(struct pie_renderer *render) {
  if (render && render->gpu)
    render->gpu->last_menu = NULL;
}

void render_resize(struct pie_renderer *render, int width, int height) {
  if (!render || !render->gpu || width <= 0 || height <= 0)
    return;
  if (render->width == width && render->height == height)
    return;
  render->width = width;
  render->height = height;
  if (render->gpu->egl_window) {
    wl_egl_window_resize(render->gpu->egl_window, width, height, 0, 0);
  }
  render_invalidate_labels(render);
}

void render_reset_open_anim(struct pie_renderer *render) {
  if (!render || !render->gpu)
    return;
  render->gpu->open_time_s = now_seconds();
  render->gpu->last_time_s = render->gpu->open_time_s;
  memset(render->gpu->hover_amt, 0, sizeof(render->gpu->hover_amt));
}

void render_clear_frame(struct pie_renderer *render) {
  if (!render || !render->gpu)
    return;
  struct pie_gpu *gpu = render->gpu;
  eglMakeCurrent(gpu->egl_display, gpu->egl_surface, gpu->egl_surface,
                 gpu->egl_context);
  glViewport(0, 0, render->width, render->height);
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  eglSwapBuffers(gpu->egl_display, gpu->egl_surface);
}

static GLuint compile_shader(GLenum type, const char *src) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &src, NULL);
  glCompileShader(shader);
  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (ok == 0) {
    GLchar loginfo[512];
    glGetShaderInfoLog(shader, sizeof(loginfo), NULL, loginfo);
    fprintf(stderr, "%s\n", loginfo);
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

static GLuint create_program(const char *vert_src, const char *frag_src) {
  GLuint vertshader = compile_shader(GL_VERTEX_SHADER, vert_src);
  GLuint fragshader = compile_shader(GL_FRAGMENT_SHADER, frag_src);
  if (vertshader == 0 || fragshader == 0) {
    glDeleteShader(vertshader);
    glDeleteShader(fragshader);
    return 0;
  }

  GLuint program = glCreateProgram();
  glAttachShader(program, vertshader);
  glAttachShader(program, fragshader);
  glLinkProgram(program);
  glDeleteShader(fragshader);
  glDeleteShader(vertshader);
  GLint ok = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (ok == 0) {
    GLchar loginfo[512];
    glGetProgramInfoLog(program, sizeof(loginfo), NULL, loginfo);
    glDeleteProgram(program);
    fprintf(stderr, "%s \n", loginfo);
    return 0;
  }
  return program;
}

bool init_gpu_renderer(struct pie_renderer *render, struct wl_display *display,
                       struct wl_surface *surface, int width, int height) {
  if (render == NULL || display == NULL || surface == NULL) {
    return false;
  }
  struct pie_gpu *piegpu = calloc(1, sizeof(struct pie_gpu));
  if (piegpu == NULL) {
    return false;
  }
  render->gpu = piegpu;
  render->height = height;
  render->width = width;
  piegpu->egl_display = EGL_NO_DISPLAY;
  piegpu->egl_context = EGL_NO_CONTEXT;
  piegpu->egl_surface = EGL_NO_SURFACE;
  piegpu->egl_display = eglGetDisplay((EGLNativeDisplayType)display);
  if (piegpu->egl_display == EGL_NO_DISPLAY ||
      !eglInitialize(piegpu->egl_display, NULL, NULL)) {
    fprintf(stderr, "[gpu] eglInitialize failed\n");
    render_cleanup(render);
    return false;
  }

  if (!eglBindAPI(EGL_OPENGL_ES_API)) {
    fprintf(stderr, "[gpu] eglBindAPI failed\n");
    render_cleanup(render);
    return false;
  }
  const EGLint cfg_attribs[] = {
      EGL_SURFACE_TYPE,
      EGL_WINDOW_BIT,
      EGL_RED_SIZE,
      8,
      EGL_GREEN_SIZE,
      8,
      EGL_BLUE_SIZE,
      8,
      EGL_ALPHA_SIZE,
      8,
      EGL_RENDERABLE_TYPE,
      EGL_OPENGL_ES3_BIT,
      EGL_NONE,
  };

  EGLConfig cfg = NULL;
  EGLint num_cfg = 0;

  if (!eglChooseConfig(piegpu->egl_display, cfg_attribs, &cfg, 1, &num_cfg) ||
      num_cfg < 1) {
    fprintf(stderr, "[gpu] eglChooseConfig failed\n");
    render_cleanup(render);
    return false;
  }
  piegpu->egl_window = wl_egl_window_create(surface, width, height);
  if (!piegpu->egl_window) {
    fprintf(stderr, "[gpu] wl_egl_window_create failed\n");
    render_cleanup(render);
    return false;
  }

  piegpu->egl_surface = eglCreateWindowSurface(
      piegpu->egl_display, cfg, (EGLNativeWindowType)piegpu->egl_window, NULL);

  const EGLint ctx_attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  piegpu->egl_context =
      eglCreateContext(piegpu->egl_display, cfg, EGL_NO_CONTEXT, ctx_attribs);
  if (piegpu->egl_surface == EGL_NO_SURFACE ||
      piegpu->egl_context == EGL_NO_CONTEXT) {
    fprintf(stderr, "[gpu] Failed to create EGL surface/context\n");
    render_cleanup(render);
    return false;
  }

  if (!eglMakeCurrent(piegpu->egl_display, piegpu->egl_surface,
                      piegpu->egl_surface, piegpu->egl_context)) {
    fprintf(stderr, "[gpu] eglMakeCurrent failed\n");
    render_cleanup(render);
    return false;
  }

  eglSwapInterval(piegpu->egl_display, 0);

  glGenVertexArrays(1, &piegpu->vao);
  piegpu->program = create_program(VERT_SRC, FRAG_SRC);
  if (!piegpu->program) {
    render_cleanup(render);
    return false;
  }

  cache_uniforms(piegpu);
  piegpu->start_time_s = now_seconds();
  piegpu->open_time_s = piegpu->start_time_s;
  piegpu->last_time_s = piegpu->start_time_s;

  glGenTextures(1, &piegpu->label_tex);
  glBindTexture(GL_TEXTURE_2D, piegpu->label_tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  return true;
}

static bool draw_slice_icon(cairo_t *cr, const char *path, double cx, double cy,
                            double icon_sz, double raster_scale) {
  if (!path || path[0] == '\0')
    return false;

  int iw = 0, ih = 0;
  unsigned char *rgba = NULL;
  bool from_stbi = false;

  if (has_svg_ext(path)) {
    NSVGimage *img = nsvgParseFromFile(path, "px", 96.0f);
    if (!img)
      return false;
    NSVGrasterizer *rast = nsvgCreateRasterizer();
    if (!rast) {
      nsvgDelete(img);
      return false;
    }
    double rsz = icon_sz * ((raster_scale > 0.0) ? raster_scale : 1.0);
    iw = (int)lround(rsz);
    ih = (int)lround(rsz);
    if (iw < 1)
      iw = 1;
    if (ih < 1)
      ih = 1;
    float scale = (img->width > 0.0f && img->height > 0.0f)
                      ? (float)iw /
                            (img->width > img->height ? img->width : img->height)
                      : 1.0f;
    rgba = calloc((size_t)iw * (size_t)ih * 4, 1);
    if (rgba) {
      float ox = ((float)iw - img->width * scale) * 0.5f;
      float oy = ((float)ih - img->height * scale) * 0.5f;
      nsvgRasterize(rast, img, ox, oy, scale, rgba, iw, ih, iw * 4);
    }
    nsvgDeleteRasterizer(rast);
    nsvgDelete(img);
  } else {
    int comp = 0;
    rgba = stbi_load(path, &iw, &ih, &comp, 4);
    from_stbi = true;
  }

  if (!rgba || iw <= 0 || ih <= 0) {
    if (rgba) {
      if (from_stbi)
        stbi_image_free(rgba);
      else
        free(rgba);
    }
    return false;
  }

  unsigned char *bgra = malloc((size_t)iw * (size_t)ih * 4);
  if (!bgra) {
    if (from_stbi)
      stbi_image_free(rgba);
    else
      free(rgba);
    return false;
  }

  for (int p = 0; p < iw * ih; p++) {
    unsigned char r = rgba[p * 4 + 0];
    unsigned char g = rgba[p * 4 + 1];
    unsigned char b = rgba[p * 4 + 2];
    unsigned char a = rgba[p * 4 + 3];
    bgra[p * 4 + 0] = (unsigned char)((b * a) / 255);
    bgra[p * 4 + 1] = (unsigned char)((g * a) / 255);
    bgra[p * 4 + 2] = (unsigned char)((r * a) / 255);
    bgra[p * 4 + 3] = a;
  }

  if (from_stbi)
    stbi_image_free(rgba);
  else
    free(rgba);

  cairo_surface_t *icon_surf = cairo_image_surface_create_for_data(
      bgra, CAIRO_FORMAT_ARGB32, iw, ih, iw * 4);
  double sx = icon_sz / (double)iw;
  double sy = icon_sz / (double)ih;
  double s = (sx < sy) ? sx : sy;

  cairo_save(cr);
  cairo_translate(cr, cx - ((double)iw * s) * 0.5,
                  cy - ((double)ih * s) * 0.5);
  cairo_scale(cr, s, s);
  cairo_set_source_surface(cr, icon_surf, 0.0, 0.0);
  cairo_paint(cr);
  cairo_restore(cr);

  cairo_surface_destroy(icon_surf);
  free(bgra);
  return true;
}

static void update_label_texture(struct pie_renderer *render,
                                 const struct pie_content *menu,
                                 const struct pie_style *style) {
  struct pie_gpu *gpu = render->gpu;
  int w = render->width;
  int h = render->height;

  cairo_surface_t *surf =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  cairo_t *cr = cairo_create(surf);

  cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

  double ui_scale = (style->scale > 0.0) ? style->scale : 1.0;
  cairo_save(cr);
  cairo_scale(cr, ui_scale, ui_scale);

  const char *family = style->font_family ? style->font_family : "Sans";
  double fsize = (style->font_size > 0.0) ? style->font_size : 13.0;
  cairo_select_font_face(cr, family, CAIRO_FONT_SLANT_NORMAL,
                         CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr, fsize);

  double cx0 = ((double)w / ui_scale) * 0.5;
  double cy0 = ((double)h / ui_scale) * 0.5;
  double label_r = (style->inner_radius + style->outer_radius) * 0.5;
  int count = menu->slice_count;

  if (count > 0) {
    double slice_angle = (2.0 * M_PI) / (double)count;
    for (int i = 0; i < count; i++) {
      const char *name = menu->slices[i].name;
      const char *icon = menu->slices[i].icon;
      double angle = ((double)i + 0.5) * slice_angle - (M_PI * 0.5);
      double tx = cx0 + cos(angle) * label_r;
      double ty = cy0 + sin(angle) * label_r;

      bool drew_icon = false;
      if (icon && icon[0] != '\0') {
        double icon_y = (name && name[0] != '\0') ? (ty - 10.0) : ty;
        drew_icon = draw_slice_icon(cr, icon, tx, icon_y, 24.0, ui_scale);
      }

      if (name && name[0] != '\0') {
        struct css_color tc = style->text_color;
        if (i < CSS_MAX_SLICES && style->children[i] &&
            (style->children[i]->set_mask & CSS_PROP_TEXT_COLOR)) {
          tc = style->children[i]->text_color;
        }
        cairo_set_source_rgba(cr, tc.r, tc.g, tc.b, tc.a);

        double text_y = drew_icon ? (ty + 14.0) : ty;
        cairo_text_extents_t ext;
        cairo_text_extents(cr, name, &ext);
        cairo_move_to(cr, tx - (ext.width * 0.5 + ext.x_bearing),
                      text_y - (ext.height * 0.5 + ext.y_bearing));
        cairo_show_text(cr, name);
      }
    }
  }

  if (menu->center_name && menu->center_name[0] != '\0') {
    cairo_set_source_rgba(cr, style->text_color.r, style->text_color.g,
                          style->text_color.b, style->text_color.a);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, menu->center_name, &ext);
    cairo_move_to(cr, cx0 - (ext.width * 0.5 + ext.x_bearing),
                  cy0 - (ext.height * 0.5 + ext.y_bearing));
    cairo_show_text(cr, menu->center_name);
  }

  cairo_restore(cr);

  cairo_surface_flush(surf);
  unsigned char *pixels = cairo_image_surface_get_data(surf);

  glBindTexture(GL_TEXTURE_2D, gpu->label_tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               pixels);

  cairo_destroy(cr);
  cairo_surface_destroy(surf);
}

static void store_color(float out[4], const struct css_color *c) {
  out[0] = (float)c->r;
  out[1] = (float)c->g;
  out[2] = (float)c->b;
  out[3] = (float)c->a;
}

void render_next_frame(struct pie_renderer *render,
                       const struct pie_content *menu,
                       const struct pie_style *style,
                       int hovered, float mouse_dx, float mouse_dy) {
  if (!render || !render->gpu || !menu || !style)
    return;

  struct pie_gpu *gpu = render->gpu;

  if (gpu->last_menu != menu) {
    memset(gpu->hover_amt, 0, sizeof(gpu->hover_amt));
    update_label_texture(render, menu, style);
    gpu->last_menu = menu;
  }

  double now = now_seconds();
  double dt = now - gpu->last_time_s;
  gpu->last_time_s = now;
  if (dt < 0.0 || dt > 0.1)
    dt = 0.016;

  double trans_ms = style->slice_hover.transition_ms;
  double speed = (trans_ms > 1.0) ? (1000.0 / trans_ms) : 100.0;
  float step = (float)(1.0 - exp(-speed * dt));

  float slice_bgs[CSS_MAX_SLICES * 4];
  float slice_borders[CSS_MAX_SLICES * 4];
  float hover_bgs[CSS_MAX_SLICES * 4];
  float hover_borders[CSS_MAX_SLICES * 4];
  float hover_glows[CSS_MAX_SLICES * 4];

  for (int i = 0; i < CSS_MAX_SLICES; i++) {
    float target = (i == hovered) ? 1.0f : 0.0f;
    gpu->hover_amt[i] += (target - gpu->hover_amt[i]) * step;
    if (fabsf(target - gpu->hover_amt[i]) < 0.002f)
      gpu->hover_amt[i] = target;

    const struct slice_style *ov = style->children[i];
    const struct slice_style *ovh = style->children_hover[i];

    const struct css_color *sbg =
        (ov && (ov->set_mask & CSS_PROP_BG_COLOR)) ? &ov->bg_color
                                                   : &style->slice_base.bg_color;
    const struct css_color *sbd =
        (ov && (ov->set_mask & CSS_PROP_BORDER_COLOR))
            ? &ov->border_color
            : &style->slice_base.border_color;
    const struct css_color *hbg =
        (ovh && (ovh->set_mask & CSS_PROP_BG_COLOR))
            ? &ovh->bg_color
            : &style->slice_hover.bg_color;
    const struct css_color *hbd =
        (ovh && (ovh->set_mask & CSS_PROP_BORDER_COLOR))
            ? &ovh->border_color
            : &style->slice_hover.border_color;
    const struct css_color *hgw =
        (ovh && (ovh->set_mask & CSS_PROP_GLOW_COLOR))
            ? &ovh->glow_color
            : &style->slice_hover.glow_color;

    store_color(&slice_bgs[i * 4], sbg);
    store_color(&slice_borders[i * 4], sbd);
    store_color(&hover_bgs[i * 4], hbg);
    store_color(&hover_borders[i * 4], hbd);
    store_color(&hover_glows[i * 4], hgw);
  }

  glViewport(0, 0, render->width, render->height);
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(gpu->program);

  float ui_scale = (style->scale > 0.0) ? (float)style->scale : 1.0f;
  glUniform1f(gpu->u_size, (float)render->width / ui_scale);
  glUniform1f(gpu->u_inner_radius, (float)style->inner_radius);
  glUniform1f(gpu->u_outer_radius, (float)style->outer_radius);
  glUniform1f(gpu->u_gap, (float)style->gap);
  glUniform1i(gpu->u_slice_count, menu->slice_count);
  glUniform2f(gpu->u_mouse, mouse_dx / ui_scale, mouse_dy / ui_scale);
  float open_t = (float)(now - gpu->open_time_s);
  if (open_t < 0.0f)
    open_t = 0.0f;
  float open_scale = (open_t < 0.7f)
                         ? (1.0f - expf(-10.0f * open_t) * cosf(19.0f * open_t))
                         : 1.0f;

  glUniform1f(gpu->u_time, (float)(now - gpu->start_time_s));
  glUniform1f(gpu->u_open_scale, open_scale);
  glUniform1f(gpu->u_hover_scale, (float)style->slice_hover.scale);
  glUniform1fv(gpu->u_hover_amt, CSS_MAX_SLICES, gpu->hover_amt);

  glUniform4f(gpu->u_center_bg, (float)style->center.bg_color.r,
              (float)style->center.bg_color.g, (float)style->center.bg_color.b,
              (float)style->center.bg_color.a);
  glUniform4f(gpu->u_center_border, (float)style->center.border_color.r,
              (float)style->center.border_color.g,
              (float)style->center.border_color.b,
              (float)style->center.border_color.a);
  glUniform1f(gpu->u_center_border_w, (float)style->center.border_width);
  glUniform1f(gpu->u_slice_border_w, (float)style->slice_base.border_width);
  glUniform1f(gpu->u_hover_glow_r, (float)style->slice_hover.glow_radius);

  glUniform4fv(gpu->u_slice_bgs, CSS_MAX_SLICES, slice_bgs);
  glUniform4fv(gpu->u_slice_borders, CSS_MAX_SLICES, slice_borders);
  glUniform4fv(gpu->u_hover_bgs, CSS_MAX_SLICES, hover_bgs);
  glUniform4fv(gpu->u_hover_borders, CSS_MAX_SLICES, hover_borders);
  glUniform4fv(gpu->u_hover_glows, CSS_MAX_SLICES, hover_glows);

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, gpu->label_tex);
  glUniform1i(gpu->u_labels, 0);

  glBindVertexArray(gpu->vao);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  eglSwapBuffers(gpu->egl_display, gpu->egl_surface);
}

void render_cleanup(struct pie_renderer *render) {
  if (!render || !render->gpu)
    return;

  struct pie_gpu *gpu = render->gpu;

  if (gpu->egl_display != EGL_NO_DISPLAY) {
    if (gpu->egl_context != EGL_NO_CONTEXT) {
      eglMakeCurrent(gpu->egl_display, gpu->egl_surface, gpu->egl_surface,
                     gpu->egl_context);
      if (gpu->program)
        glDeleteProgram(gpu->program);
      if (gpu->vao)
        glDeleteVertexArrays(1, &gpu->vao);
      if (gpu->label_tex)
        glDeleteTextures(1, &gpu->label_tex);
    }
    eglMakeCurrent(gpu->egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                   EGL_NO_CONTEXT);
    if (gpu->egl_surface != EGL_NO_SURFACE)
      eglDestroySurface(gpu->egl_display, gpu->egl_surface);
    if (gpu->egl_context != EGL_NO_CONTEXT)
      eglDestroyContext(gpu->egl_display, gpu->egl_context);
    eglTerminate(gpu->egl_display);
  }

  if (gpu->egl_window)
    wl_egl_window_destroy(gpu->egl_window);

  free(gpu);
  render->gpu = NULL;
}
