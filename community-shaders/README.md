# Community Shaders

User-contributed GLSL ES 3.00 fragment shaders for `mypie`.

These shaders are optional and are not installed automatically — pick any shader you like, copy its `.frag` file into `~/.config/mypie/themes/`, and switch live with `mypie --shader <name>`.

---

## Gallery

| Shader | Author | Preview | Notes |
| :--- | :--- | :--- | :--- |
| *(Be the first to submit a shader!)* | — | — | See [How to Submit](#how-to-submit) |

---

## Using a Community Shader

```sh
cp community-shaders/<name>/<name>.frag ~/.config/mypie/themes/
mypie --shader <name>
```

If the shader folder includes a `style.css` snippet, merge any recommended values (`size`, `inner-radius`, `outer-radius`, `scale`, `#Slice:hover`, etc.) into `~/.config/mypie/style.css` and run `mypie --reload`.

---

## How to Submit

1. Fork this repository and create a folder under `community-shaders/`:
   ```text
   community-shaders/<name>/
   ├── <name>.frag       # required — GLSL ES 3.00 fragment shader
   ├── preview.png       # required — screenshot or preview.gif
   ├── style.css         # optional — recommended style.css snippet
   └── README.md         # optional — short description, author, notes
   ```
   Use lowercase letters, numbers, and hyphens for `<name>` (e.g. `neon-ring`).
2. Test it locally by copying `<name>.frag` into `~/.config/mypie/themes/` and running `mypie --shader <name>` (confirm no GLSL compile errors appear on `stderr`).
3. Add a row to the [Gallery](#gallery) table above.
4. Open a Pull Request!

For the uniform contract, coordinate system, and starter template, see [SHADERS.md](../SHADERS.md).

---

## Submission Checklist

- [ ] Compiles cleanly as GLSL ES 3.00 (`#version 300 es`) with `mypie --shader <name>`
- [ ] Works with premultiplied alpha output and composites `u_labels` cleanly
- [ ] Handles different slice counts (`1..15`) and respects `u_size`, `u_inner_radius`, and `u_outer_radius`
- [ ] Includes a `preview.png` or `preview.gif`
- [ ] No unrelated edits outside `community-shaders/`
