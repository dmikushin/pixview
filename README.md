# pixview

Minimal image viewer built with C++ and GTK4 (gtkmm-4.0).

## Features

- **Fill-fit scaling** — images always fill the window area (with upscale), aspect ratio preserved
- **Directory navigation** — open one image, browse the entire directory
- **Hardware keycode bindings** — all hotkeys work regardless of keyboard layout
- **Zoom** around cursor (mouse wheel) + **pan** (drag)
- **Transforms** — rotate, flip, crop with save
- **Thumbnail grid** — browse directory as a grid of previews
- **Fullscreen** mode

## Keybindings

| Key | Action |
|-----|--------|
| Left/Right | Previous/next image |
| Home/End | First/last image |
| R | Rotate 90° CW |
| Shift+R | Rotate 90° CCW |
| F | Flip horizontal |
| Shift+F | Flip vertical |
| T | Toggle thumbnail grid |
| C | Start crop (drag to select, Enter to apply) |
| Space | Reset zoom/pan |
| F11 | Toggle fullscreen |
| Q / Esc | Quit |

## Build

```sh
# Dependencies (Arch Linux)
sudo pacman -S gtkmm-4.0

# Build
meson setup build
meson compile -C build
```

## Usage

```sh
./build/pixview /path/to/image.png
```

## Supported formats

PNG, JPEG, GIF, WebP, TIFF, BMP, SVG, HEIF, JXL, AVIF — anything supported by gdk-pixbuf.
