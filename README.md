# mypie

A lightweight, native C11 Wayland/Hyprland radial (pie) launcher daemon with a live-swappable OpenGL ES fragment shader pipeline, Cairo label & SVG/PNG icon overlays, nested submenus, and hot-reloadable configuration.

<p align="center">
  <img src="docs/preview.png" alt="mypie radial launcher preview" width="420" />
</p>

---

## Features

- **Low-overhead daemon:** Sleeps at 0% CPU in `poll()` across IPC, Wayland, and animation `timerfd` descriptors.
- **Native Wayland overlay:** Fullscreen `wlr-layer-shell` net (`exclusive_zone = -1`, 1×1 `wp_viewporter`-scaled transparent buffer) with a desynced `wl_subsurface` for crisp rendering directly under the cursor.
- **Live-swappable GPU shaders:** Drop `.frag` files into `~/.config/mypie/themes/` and switch live with `mypie --shader <name>` (safe fallback on compile errors).
- **Smooth animations:** Damped spring pop-in on open, exponential hover easing, angular slice expansion with neighbor squeezing, outer neon glow, and cursor spotlight.
- **Cairo text + icons:** Anti-aliased labels and SVG/PNG slice icons (`nanosvg` + `stb_image`) rendered to a cached GPU texture.
- **Nested submenus & actions:** Supports `exec` commands (detached double-fork with `MYPIE_ORIGIN_X` / `MYPIE_ORIGIN_Y` passed for cursor-relative scripts), `shortcut` dispatch, and nested `child` submenus.
- **CSS-inspired styling:** Configure radii, gaps, font, layout colors, global UI `scale`, hover scale, transitions, and `#SliceName:hover` overrides in `~/.config/mypie/style.css`.
- **Hyprland Lua integration:** Automatically registers/unregisters your configured hotkey using Hyprland's Lua API (`hl.bind` / `hl.unbind`).

---

## Compatibility

`mypie` is built for Linux desktops running **Wayland** with a **`wlr-layer-shell`** compositor.

- **Tested & primary target:** **Hyprland 0.57+** (uses Hyprland's Lua `hl.bind` / `hl.unbind` API for automatic hotkey registration and `hyprctl cursorpos` for exact cursor placement).
- **Other `wlr-layer-shell` compositors (Sway, River, Niri, labwc, etc.):** The overlay, shader rendering, IPC, and CLI (`mypie --toggle`) use standard Wayland protocols, though automatic hotkey binding and `cursorpos` lookup currently target Hyprland.
- **Not supported:** X11-only sessions, or compositors without `wlr-layer-shell` (e.g., stock GNOME/Mutter).
- **Supported Linux distributions:** Any modern rolling or recent LTS distro with `meson >= 1.8.0`, `wayland >= 1.20`, `cairo`, and OpenGL ES 3.0 drivers (Mesa/NVIDIA):
  - **Arch Linux / EndeavourOS / CachyOS** (recommended)
  - **Fedora** (recent releases with `meson >= 1.8`)
  - **Debian Testing/Sid & Ubuntu** (recent releases; check `meson --version` is `>= 1.8.0`)
  - **openSUSE Tumbleweed**
  - **NixOS / Void / Gentoo** (if not using `systemd`, autostart `mypie` from your compositor config instead)

---

## Dependencies

- `meson >= 1.8.0`, `ninja`, C11 compiler (`gcc` / `clang`)
- `wayland-client`, `wayland-scanner`, `wayland-egl`
- `egl`, `glesv2` (OpenGL ES 3.0)
- `cairo`
- Optional runtime tools depending on your `menu.conf`: `hyprctl`, `jq`, `playerctl`, `wpctl`, `wofi`

### Install Build Dependencies
- **Arch Linux:**
  ```sh
  sudo pacman -S meson ninja gcc wayland wayland-protocols mesa cairo
  ```
- **Fedora:**
  ```sh
  sudo dnf install meson ninja-build gcc wayland-devel wayland-protocols-devel mesa-libEGL-devel mesa-libGLES-devel cairo-devel
  ```
- **Debian / Ubuntu:**
  ```sh
  sudo apt install meson ninja-build gcc libwayland-dev wayland-protocols libegl-dev libgles-dev libcairo2-dev
  ```
- **openSUSE Tumbleweed:**
  ```sh
  sudo zypper install meson ninja gcc wayland-devel wayland-protocols-devel Mesa-libEGL-devel Mesa-libGLESv3-devel cairo-devel
  ```

---

## Build & Install

### Quick Install (with systemd user autostart)
Run from an environment where `meson`, `ninja`, and the build dependencies above are installed:
```sh
./install.sh
```
This configures and builds with Meson/Ninja, installs to `~/.local` (override with `PREFIX=/usr/local ./install.sh`), installs `mypie.service` as a systemd user unit, seeds starter configs in `~/.config/mypie/` (without overwriting existing files), and enables the daemon on login.

Make sure `$PREFIX/bin` (by default `~/.local/bin`) is in your `PATH`.

### Manual Build
```sh
meson setup --prefix="$HOME/.local" build .
ninja -C build
meson install -C build
```

### Autostart Options
- **systemd user service (recommended):**
  ```sh
  systemctl --user enable --now mypie.service
  ```
  The unit sets `KillMode=process` so restarting `mypie.service` does not terminate apps launched from the pie menu.
- **Hyprland Lua config (alternative):**
  ```lua
  hl.exec_once("mypie")
  ```

### Hyprland Hotkey Setup (Recommended)
`mypie` automatically registers the `hotkey` from `~/.config/mypie/menu.conf` at startup using `hyprctl eval`. However, **Hyprland clears runtime `hl.bind()` registrations on any config reload** — including on login if a shell (such as DMS/Quickshell) writes included `.lua` files like `colors.lua` or `layout.lua` right after `mypie` starts.

To make your hotkey survive every reload, add a static bind in your Hyprland Lua config (`~/.config/hypr/hyprland.lua`, or `~/.config/hypr/dms/binds-user.lua` if using DMS):

```lua
hl.bind("mouse:275", hl.dsp.exec_cmd("mypie --toggle"))
```
*(If Hyprland's `PATH` doesn't include `~/.local/bin`, use the full path, e.g. `os.getenv("HOME") .. "/.local/bin/mypie --toggle"` or `"/home/<user>/.local/bin/mypie --toggle"`.)*

### Quick Check & Troubleshooting
```sh
systemctl --user status mypie.service   # verify the daemon is running
mypie --toggle                          # test IPC directly (bypasses hotkey)
hyprctl binds | grep -B 4 -A 5 275      # confirm your hotkey is registered
```
- If `mypie --toggle` works but your hotkey doesn't, your bind was cleared by a Hyprland config reload — add the static `hl.bind(...)` above.
- If `systemctl --user status mypie.service` shows `active (running)` with little or no log output, that's normal: `stdout` is buffered when piped to journald and flushes on exit.

---

## CLI Usage

```sh
mypie                      # Start the background daemon
mypie --toggle             # Toggle the pie menu at the cursor
mypie --reload             # Hot-reload menu.conf, style.css, and active shader
mypie --list-shaders       # List built-in "default" + *.frag in ~/.config/mypie/themes/
mypie --shader <name>      # Switch shader live (persists in ~/.config/mypie/active-shader)
mypie --shader default     # Switch back to the built-in shader
mypie --quit               # Stop the daemon cleanly
mypie --reset              # Restart the daemon
```

---

## Configuration

All user files live in `~/.config/mypie/`:

| File / Folder | Purpose |
| :--- | :--- |
| `menu.conf` | Hotkey, top-level slices, `exec`/`shortcut`/`icon`, and nested submenus |
| `style.css` | Geometry (`size`, `inner-radius`, `outer-radius`, `gap`), fonts, colors, `scale`, `transition`, and `#Name:hover` overrides |
| `themes/*.frag` | Custom GLSL ES 3.00 fragment shaders |
| `icons/` | SVG or PNG icons referenced from `menu.conf` |
| `active-shader` | Saved name/path of the currently selected shader |

See [examples/menu.conf](examples/menu.conf) and [examples/style.css](examples/style.css) for starter configs.

### Scaling
To make the entire pie menu larger or smaller **without** manually recalculating `inner-radius`, `outer-radius`, `gap`, `border-width`, `font-size`, or `glow-radius`, set `scale` inside `pie { ... }` in `~/.config/mypie/style.css`:

```css
pie {
  size: 400;
  scale: 2;   /* 800×800 crisp physical pixels (default: 1.0) */
}
```

- `size` is the logical canvas side; physical window and GPU buffer dimensions are `size * scale`.
- The shader renders natively at the full physical resolution, Cairo scales text cleanly, and SVG icons are rasterized at `24 * scale` px (PNG icons remain sharp up to their native image resolution).
- Non-positive values (`<= 0`) are ignored.
- Per-slice `slice:hover { scale: ...; }` is independent and continues to control hover pop-out.
- Running `mypie --reload` resizes the GPU window buffer and recenters the menu live.

### Custom Shaders
Want to create your own `.frag` shader? Read the full uniform contract, coordinate math, and starter template in **[SHADERS.md](SHADERS.md)**.

Want to browse or share shaders with others? Check out **[community-shaders/](community-shaders/README.md)** and open a PR with your `<name>.frag`, a preview image, and optional `style.css` snippet.

---

## Inspiration

`mypie` is inspired by [**Kando**](https://kando.menu/), an awesome cross-platform pie menu built with Electron (HTML/CSS/JS). Kando brings great UX, rich themes, and a visual editor across Linux, Windows, and macOS.

`mypie` explores a smaller, native Wayland/Hyprland-first approach written in C11 with direct OpenGL ES 3.0 fragment shaders:

| | `mypie` (measured locally) | Kando (typical reported) |
| :--- | :--- | :--- |
| **Stack** | Native C11 + Wayland + OpenGL ES 3.0 + Cairo | Electron (Chromium + Node.js) |
| **Processes** | Single daemon (`poll()` + `timerfd`) | Multi-process Electron app |
| **Idle CPU** | `~0%` sleeping in `poll()` (`694ms` total over `4m 39s`) | Low when idle |
| **Memory** | **`~35.6 MB`** systemd cgroup (`peak: 41.5 MB`; `~110 MB` raw RSS incl. shared Mesa/Cairo libs) | **`~100–300 MB`** |
| **Platform** | Linux (Wayland / `wlr-layer-shell`, primary: Hyprland) | Linux, Windows, macOS |
| **Theming** | `style.css` + live-swappable `.frag` GLSL shaders | CSS themes + GUI editor |

> **Why the big memory difference?** `mypie` runs as a single native C11 process with no bundled browser runtime, using roughly **3×–8× less dedicated memory** than a typical Electron-based menu (`~36 MB` cgroup vs. `~100–300 MB`). Note that raw `RSS` tools show higher numbers because they count shared `.so` libraries (Mesa/EGL/Cairo) already mapped by other desktop processes.

---

## AI Disclosure & Project Contributions

This project was built **with AI assistance** as part of learning Wayland, Linux systems programming, and C architecture.

- **AI-assisted components:**
  - **`src/render.c` (OpenGL ES / EGL GPU renderer)** and the **GLSL `.frag` shaders** (including `shaders/default.frag`, hover squeeze/spring animations, and Cairo/icon texture integration) were **primarily built with AI assistance**.
  - Packaging scripts, documentation drafts, and parts of the bug-fixing/refactoring (such as the Wayland `poll()`/`wl_display_prepare_read()` deadlock fix and external shader hot-reload) were also assisted by AI.
- **Personal contributions:**
  - Project vision, radial launcher architecture, theme/shader-ecosystem design, and UX decisions (e.g., separate `menu.conf` and `style.css`, `~/.config/mypie/themes/*.frag` workflow, Kando-style sizing, slice layout, hover squeeze & spring pop-in behavior).
  - Core learning and implementation across the Wayland layer-shell/subsurface setup, UNIX domain socket IPC (`src/ipc.c`), `poll()` + `timerfd` event loop (`src/main.c`), `menu.conf` parser (`src/pie.c`), `style.css` FSM parser design (`src/css.c`), Hyprland Lua hotkey/action integration (`src/actions.c`), custom workflow configs/scripts, SVG icon setup, and live testing/debugging on Hyprland.

---

## License

Licensed under the **MIT + NO CLAUDE License (MITNC-1.0)** (`LicenseRef-MITNC-1.0`). See [LICENSE](LICENSE) for full terms.
