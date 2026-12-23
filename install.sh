#!/bin/sh
set -e

PREFIX="${PREFIX:-$HOME/.local}"
BUILD_DIR="build"
CFG_DIR="${HOME}/.config/mypie"

echo "[mypie] Configuring (prefix: $PREFIX)..."
if [ -d "$BUILD_DIR" ]; then
  meson setup --reconfigure --prefix="$PREFIX" "$BUILD_DIR" .
else
  meson setup --prefix="$PREFIX" "$BUILD_DIR" .
fi

echo "[mypie] Building..."
ninja -C "$BUILD_DIR"

echo "[mypie] Installing..."
meson install -C "$BUILD_DIR"

echo "[mypie] Setting up user config at $CFG_DIR..."
mkdir -p "$CFG_DIR/themes" "$CFG_DIR/icons"

if [ ! -e "$CFG_DIR/menu.conf" ]; then
  sed "s|~|$HOME|g" examples/menu.conf > "$CFG_DIR/menu.conf"
  echo "  created $CFG_DIR/menu.conf"
fi
if [ ! -e "$CFG_DIR/style.css" ]; then
  cp examples/style.css "$CFG_DIR/style.css"
  echo "  created $CFG_DIR/style.css"
fi
if [ ! -e "$CFG_DIR/themes/default.frag" ]; then
  cp shaders/default.frag "$CFG_DIR/themes/default.frag"
  echo "  created $CFG_DIR/themes/default.frag"
fi
cp -n icons/*.svg "$CFG_DIR/icons/" 2>/dev/null || true

if command -v systemctl >/dev/null 2>&1; then
  echo "[mypie] Enabling systemd user service (autostart on login)..."
  systemctl --user daemon-reload
  systemctl --user enable --now mypie.service || {
    echo "[mypie] Note: could not start mypie.service right now."
    echo "        Start it later with: systemctl --user start mypie.service"
  }
else
  echo "[mypie] systemctl not found. Add autostart manually in Hyprland:"
  echo '        hl.exec_once("mypie")'
fi

echo "[mypie] Done! Make sure $PREFIX/bin is in your PATH."
