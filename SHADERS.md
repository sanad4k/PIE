# Writing Custom Shaders for `mypie`

`mypie` renders the entire radial menu using an **OpenGL ES 3.0 fragment shader** (GLSL ES 300). You can write, share, and hot-swap custom shaders without editing C code, recompiling, or modifying `style.css`.

---

## Quick Start

1. Place your `.frag` file in:
   ```text
   ~/.config/mypie/themes/<name>.frag
   ```
   A complete starter template is included at [shaders/default.frag](shaders/default.frag).

2. List all detected shaders:
   ```sh
   mypie --list-shaders
   ```

3. Switch live (persists across restarts in `~/.config/mypie/active-shader`):
   ```sh
   mypie --shader <name>
   mypie --shader default   # return to the built-in shader
   ```

4. Instant picker with `wofi`:
   ```sh
   mypie --shader "$(mypie --list-shaders | wofi --dmenu)"
   ```

### Safe Hot-Reload
When you switch or reload a shader (`mypie --shader <name>` or `mypie --reload`), `mypie` compiles into a temporary GL program first. If your `.frag` file has a syntax error or fails to open:
- The GLSL compiler log is printed to `stderr`.
- Your **previous working shader stays active** (and `active-shader` is not overwritten).
- On startup, if the saved shader fails, `mypie` falls back to its built-in shader.

---

## Coordinate System

The vertex shader draws a fullscreen quad over the square subsurface (`u_size × u_size` pixels) and passes `in vec2 v_uv`:

- **`v_uv` range:** `(-1.0, -1.0)` at **top-left** to `(+1.0, +1.0)` at **bottom-right**.
- **Center:** `(0.0, 0.0)`.
- **Orientation:** `+Y` points **down** (flipped once in the vertex shader to match Wayland pointer coordinates).
- **Pixel space centered at origin:**
  ```glsl
  vec2 p = v_uv * (u_size * 0.5);
  float d = length(p);
  ```
- **Slice 0 angle (12 o'clock, clockwise):**
  ```glsl
  const float TWO_PI = 6.28318530718;
  const float HALF_PI = 1.57079632679;

  float a = atan(p.y, p.x) + HALF_PI;
  if (a < 0.0) a += TWO_PI;
  ```
  - `a = 0` → 12 o'clock (top)
  - `a = HALF_PI` → 3 o'clock (right)
  - `a = PI` → 6 o'clock (bottom)
  - `a = 3.0 * HALF_PI` → 9 o'clock (left)

- **Blending:** `mypie` uses premultiplied alpha (`glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`). Always premultiply RGB by alpha:
  ```glsl
  vec4 pm = vec4(col.rgb * alpha, alpha);
  ```

- **Labels & Icons (`u_labels`):** Cairo paints text and SVG/PNG icons into a `CAIRO_FORMAT_ARGB32` buffer, which is `BGRA` in little-endian memory. Swizzle `rgb` to `bgr` before compositing:
  ```glsl
  vec2 tex_uv = p / u_size + 0.5;
  vec4 lbl = texture(u_labels, tex_uv);
  lbl.rgb = lbl.bgr;
  out_col = lbl + out_col * (1.0 - lbl.a);
  ```

---

## Uniform Contract (GLSL ES 3.00)

You only need to declare the uniforms your shader uses—any omitted uniform is safely ignored by OpenGL.

| Uniform | Type | Description |
| :--- | :--- | :--- |
| `u_size` | `float` | Square canvas width/height in pixels (e.g. `560.0`) |
| `u_inner_radius` | `float` | Center hub / deadzone radius in pixels |
| `u_outer_radius` | `float` | Outer pie radius in pixels |
| `u_gap` | `float` | Gap between adjacent slices in pixels |
| `u_slice_count` | `int` | Number of slices in the active menu (`1..15`) |
| `u_mouse` | `vec2` | Cursor offset `(dx, dy)` from pie center in pixels (Y-down) |
| `u_time` | `float` | Monotonic elapsed time in seconds (for animated shaders) |
| `u_open_scale` | `float` | Damped spring pop-in factor (`0.0` → overshoot → `1.0`) |
| `u_hover_scale` | `float` | `scale` multiplier from `slice:hover` in `style.css` |
| `u_hover_amt[15]` | `float[15]` | Per-slice eased hover state (`0.0` idle → `1.0` hovered) |
| `u_center_bg` | `vec4` | `center` background color (`RGBA`, `0.0..1.0`) |
| `u_center_border` | `vec4` | `center` border color (`RGBA`, `0.0..1.0`) |
| `u_center_border_w` | `float` | `center` border width in pixels |
| `u_slice_border_w` | `float` | Slice border width in pixels |
| `u_hover_glow_r` | `float` | Hover glow radius from `slice:hover` in pixels |
| `u_slice_bgs[15]` | `vec4[15]` | Per-slice base background colors (with `#Name` overrides applied) |
| `u_slice_borders[15]` | `vec4[15]` | Per-slice base border colors |
| `u_hover_bgs[15]` | `vec4[15]` | Per-slice hover background colors (with `#Name:hover` overrides) |
| `u_hover_borders[15]` | `vec4[15]` | Per-slice hover border colors |
| `u_hover_glows[15]` | `vec4[15]` | Per-slice hover glow colors |
| `u_labels` | `sampler2D` | Premultiplied BGRA overlay containing slice labels & SVG/PNG icons |

---

## Minimal Starter Shader

Save this as `~/.config/mypie/themes/pulse.frag` and run `mypie --shader pulse`:

```glsl
#version 300 es
precision mediump float;

in vec2 v_uv;
out vec4 frag_color;

uniform float u_size;
uniform float u_inner_radius;
uniform float u_outer_radius;
uniform float u_time;
uniform float u_open_scale;
uniform vec2 u_mouse;
uniform sampler2D u_labels;

void main() {
  vec2 p = (v_uv * (u_size * 0.5)) / max(u_open_scale, 0.05);
  float d = length(p);

  float pulse = 0.5 + 0.5 * sin(u_time * 3.0);
  float ring = smoothstep(3.0, 0.0, abs(d - u_outer_radius));
  float body = smoothstep(u_outer_radius, u_outer_radius - 1.0, d)
             * smoothstep(u_inner_radius - 1.0, u_inner_radius, d);

  vec3 col = mix(vec3(0.08, 0.09, 0.14), vec3(0.35, 0.72, 1.0), ring);
  float md = length(p - u_mouse);
  col += vec3(0.25, 0.65, 1.0) * exp(-md / 45.0) * (0.35 + 0.15 * pulse);

  float a = clamp(body * 0.85 + ring, 0.0, 1.0);
  vec4 out_col = vec4(col * a, a);

  vec4 lbl = texture(u_labels, p / u_size + 0.5);
  lbl.rgb = lbl.bgr;
  out_col = lbl + out_col * (1.0 - lbl.a);

  frag_color = out_col * clamp(u_open_scale * 2.2, 0.0, 1.0);
}
```

---

## Sharing Your Shader

To share a shader with others, all they need is your `.frag` file (and optionally a matching `style.css` snippet). They drop it into `~/.config/mypie/themes/` and run `mypie --shader <name>`.

To contribute a shader to this repository, open a Pull Request adding a folder under [`community-shaders/`](community-shaders/README.md):

```text
community-shaders/<name>/
├── <name>.frag       # required
├── preview.png       # required (or preview.gif)
├── style.css         # optional — recommended style.css snippet
└── README.md         # optional — short description, author, notes
```

See [community-shaders/README.md](community-shaders/README.md) for the gallery and submission checklist.
