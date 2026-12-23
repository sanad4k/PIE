project(
  'mypie',
  'c',
  version: '0.1.0',
  meson_version: '>= 1.8.0',
  default_options: [
    'c_std=c11',
    'warning_level=2',
    'optimization=2',
  ],
)

add_project_arguments('-D_POSIX_C_SOURCE=200809L', language: 'c')

cc = meson.get_compiler('c')
m_dep  = cc.find_library('m', required: true)
rt_dep = cc.find_library('rt', required: true)

wayland_client = dependency('wayland-client')
wayland_egl = dependency('wayland-egl')
egl_dep     = dependency('egl')
glesv2_dep  = dependency('glesv2')
cairo_dep   = dependency('cairo')

# Built-in Meson Wayland scanner module
wl_mod = import('wayland')
proto_xmls = files(
  'protocol/xdg-shell.xml',
  'protocol/wlr-layer-shell-unstable-v1.xml',
  'protocol/viewporter.xml',
)
proto_code = wl_mod.scan_xml(
  proto_xmls,
  client: true,
  server: false,
  include_core_only: false,
)

inc = include_directories('include', 'third_party')

srcs = files(
  'src/main.c',
  'src/pie.c',
  'src/css.c',
  'src/render.c',
  'src/actions.c',
  'src/ipc.c',
)

executable(
  'mypie',
  srcs,
  proto_code,
  include_directories: inc,
  dependencies: [wayland_client, wayland_egl, egl_dep, glesv2_dep, cairo_dep, m_dep, rt_dep],
  install: true,
)

# Install systemd user service with resolved bindir path
conf_data = configuration_data()
conf_data.set('BINDIR', get_option('prefix') / get_option('bindir'))
systemd_unit = configure_file(
  input: 'packaging/mypie.service.in',
  output: 'mypie.service',
  configuration: conf_data,
)
install_data(
  systemd_unit,
  install_dir: get_option('prefix') / 'lib/systemd/user',
)

# Install starter shader, example configs, and bundled icons
install_data(
  'shaders/default.frag',
  install_dir: get_option('datadir') / 'mypie/shaders',
)
install_data(
  'examples/menu.conf',
  'examples/style.css',
  install_dir: get_option('datadir') / 'mypie/examples',
)
install_subdir(
  'icons',
  install_dir: get_option('datadir') / 'mypie',
)
