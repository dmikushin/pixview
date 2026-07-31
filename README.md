# pixview

Minimal image viewer built with C++ and GTK4 (gtkmm-4.0).

## Features

- **Fill-fit scaling** — images always fill the window area (with upscale), aspect ratio preserved
- **Directory navigation** — open one image, browse the entire directory
- **Hardware keycode bindings** — all hotkeys work regardless of keyboard layout
- **Zoom** around cursor (mouse wheel) + **pan** (drag)
- **Transforms** — rotate, flip, crop with save
- **Thumbnail grid** — browse directory as a grid of previews
- **Tagging** — tags stored inside the image file (XMP `dc:subject` + IPTC `Keywords`, kept in sync), so they travel with the file and are readable by digiKam, Lightroom and Explorer
- **Tag filtering** — restrict arrow-key navigation to images carrying one of the selected tags
- **Fullscreen** mode

## Keybindings

| Key | Action |
|-----|--------|
| Left/Right | Previous/next image (honours the tag filter) |
| Home/End | First/last image |
| R | Rotate 90° CW |
| Shift+R | Rotate 90° CCW |
| F | Flip horizontal |
| Shift+F | Flip vertical |
| T | Toggle thumbnail grid |
| Shift+T | Toggle tag panel |
| C | Start crop (drag to select, Enter to apply) |
| Space | Reset zoom/pan |
| F11 | Toggle fullscreen |
| Q / Esc | Quit |

## Tagging

`Shift+T` opens the tag panel. It lists every tag found across the current
directory as a chip split into two controls:

```
[⌕][ sunset ]
 │      └─ assign this tag to the current image
 └─ filter: show only images carrying this tag
```

The two states are independent — a tag can drive the filter without being
assigned to the image on screen. Type in the field and press Enter to create a
new tag. Arrow keys keep working while the panel is open (as long as the field
is empty), so a directory can be tagged without touching the mouse.

The filter stays in effect after the panel is closed; the active tags are shown
in the window title.

## Build

```sh
# Dependencies (Arch Linux)
sudo pacman -S gtkmm-4.0 exiv2

# Build
meson setup build
meson compile -C build
```

## Tests

```sh
meson test -C build
```

The tag storage and filtering logic is covered by contract tests. To run them
with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
meson setup build-asan -Db_sanitize=address,undefined
meson test -C build-asan
```

## Usage

```sh
./build/pixview /path/to/image.png
```

## Supported formats

PNG, JPEG, GIF, WebP, TIFF, BMP, SVG, HEIF, JXL, AVIF — anything supported by gdk-pixbuf.
