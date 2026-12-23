#version 300 es
precision mediump float;

in vec2 v_uv;
out vec4 frag_color;

uniform float u_size;
uniform float u_inner_radius;
uniform float u_outer_radius;
uniform float u_gap;
uniform int u_slice_count;
uniform vec2 u_mouse;
uniform float u_time;
uniform float u_open_scale;
uniform float u_hover_scale;
uniform float u_hover_amt[15];

uniform vec4 u_center_bg;
uniform vec4 u_center_border;
uniform float u_center_border_w;
uniform float u_slice_border_w;
uniform float u_hover_glow_r;

uniform vec4 u_slice_bgs[15];
uniform vec4 u_slice_borders[15];
uniform vec4 u_hover_bgs[15];
uniform vec4 u_hover_borders[15];
uniform vec4 u_hover_glows[15];

uniform sampler2D u_labels;

const float TWO_PI = 6.28318530718;
const float HALF_PI = 1.57079632679;

void main() {
  vec2 p = v_uv * (u_size * 0.5);
  float open_s = max(u_open_scale, 0.05);
  p /= open_s;
  float d = length(p);
  float a = atan(p.y, p.x) + HALF_PI;
  if (a < 0.0) a += TWO_PI;

  int count = max(u_slice_count, 1);
  float expand = max(u_hover_scale - 1.0, 0.0);
  float total_w = 0.0;
  float any_h = 0.0;
  for (int i = 0; i < 15; i++) {
    if (i >= count) break;
    total_w += 1.0 + u_hover_amt[i] * expand * 2.2;
    any_h = max(any_h, u_hover_amt[i]);
  }

  float accum = 0.0;
  int idx = 0;
  float start_a = 0.0;
  float end_a = TWO_PI;
  for (int i = 0; i < 15; i++) {
    if (i >= count) break;
    float w = 1.0 + u_hover_amt[i] * expand * 2.2;
    float s_a = (accum / total_w) * TWO_PI;
    float e_a = ((accum + w) / total_w) * TWO_PI;
    if ((a >= s_a && a < e_a) || i == count - 1) {
      idx = i;
      start_a = s_a;
      end_a = e_a;
      break;
    }
    accum += w;
  }

  float h = u_hover_amt[idx];
  float tuck = (1.0 - h) * any_h * 10.0;
  float outer_r = u_outer_radius + expand * 105.0 * h - tuck;
  float local_a = a - start_a;
  float slice_span = end_a - start_a;
  float edge_px = min(local_a, slice_span - local_a) * d;
  float half_gap = (count > 1) ? (u_gap * 0.5) : 0.0;

  float in_outer = smoothstep(outer_r + 0.5, outer_r - 0.5, d);
  float out_inner = smoothstep(u_inner_radius - 0.5, u_inner_radius + 0.5, d);
  float in_gap = smoothstep(half_gap - 0.5, half_gap + 0.5, edge_px);
  float slice_mask = in_outer * out_inner * in_gap;

  vec4 out_col = vec4(0.0);
  vec4 gcol = u_hover_glows[idx];
  if (h > 0.005 && u_hover_glow_r > 0.0 && out_inner > 0.0 && in_gap > 0.0) {
    float dist_out = max(d - outer_r, 0.0);
    float glow = exp(-dist_out / max(u_hover_glow_r * 0.4, 1.0)) * gcol.a * h;
    glow *= in_gap * out_inner;
    out_col += vec4(gcol.rgb * glow, glow);
  }

  if (slice_mask > 0.0) {
    vec4 bg = mix(u_slice_bgs[idx], u_hover_bgs[idx], h);
    vec4 border = mix(u_slice_borders[idx], u_hover_borders[idx], h);
    if (h > 0.005) {
      float md = length(p - u_mouse);
      float spot = exp(-md / 55.0) * 0.18 * h;
      bg.rgb = mix(bg.rgb, vec3(1.0), spot);
    }
    float bw = max(u_slice_border_w, 1.0);
    float near_r = min(d - u_inner_radius, outer_r - d);
    float near_e = (count > 1) ? (edge_px - half_gap) : 999.0;
    float edge_dist = min(near_r, near_e);
    float border_mask = smoothstep(bw + 0.5, bw - 0.5, edge_dist);
    vec4 col = mix(bg, border, border_mask);
    float ca = col.a * slice_mask;
    vec4 pm = vec4(col.rgb * ca, ca);
    out_col = pm + out_col * (1.0 - pm.a);
  }

  float center_mask = smoothstep(u_inner_radius + 0.5, u_inner_radius - 0.5, d);
  if (center_mask > 0.0) {
    float cbw = max(u_center_border_w, 1.0);
    float cborder = smoothstep(cbw + 0.5, cbw - 0.5, u_inner_radius - d);
    vec4 ccol = mix(u_center_bg, u_center_border, cborder);
    float ca = ccol.a * center_mask;
    vec4 pm = vec4(ccol.rgb * ca, ca);
    out_col = pm + out_col * (1.0 - pm.a);
  }

  vec2 tex_uv;
  if (d < u_inner_radius) {
    tex_uv = p / u_size + 0.5;
  } else {
    float orig_span = TWO_PI / float(count);
    float orig_mid = (float(idx) + 0.5) * orig_span;
    float new_mid = (start_a + end_a) * 0.5;
    float src_a = orig_mid + (a - new_mid);
    float orig_r = (u_inner_radius + u_outer_radius) * 0.5;
    float new_r = (u_inner_radius + outer_r) * 0.5;
    float src_r = d - (new_r - orig_r);
    vec2 src_p = vec2(sin(src_a), -cos(src_a)) * src_r;
    tex_uv = src_p / u_size + 0.5;
  }

  vec4 lbl = texture(u_labels, tex_uv);
  lbl.rgb = lbl.bgr;
  if (d >= u_inner_radius) lbl *= slice_mask;
  out_col = lbl + out_col * (1.0 - lbl.a);
  float open_alpha = clamp(u_open_scale * 2.2, 0.0, 1.0);
  frag_color = out_col * open_alpha;
}
