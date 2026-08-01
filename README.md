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
- **Delete to trash** — `Del` moves the current image to the trash and shows the next one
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
| Del | Move current image to trash, show the next one |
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

## Deleting

`Del` moves the image on screen to the trash and shows the next one, wrapping
to the first image after the last. With a tag filter active it lands on the
next image the filter matches, so deleting never drops you outside your
selection. The window closes once the directory has been emptied.

Files go to the trash rather than being unlinked, so a mis-press is
recoverable. Some filesystems have no trash — `tmpfs` (`/tmp`) among them — and
there the deletion is refused with a message in the title bar rather than
falling back to an unrecoverable delete.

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

The tags panel and the navigation filter are covered at the UI level by the
`x11` suite. It runs the real window inside a private Xvfb and feeds it genuine
X11 key and pointer events, so the key routing and the chip/funnel handlers are
exercised the way a user exercises them; click positions are taken from GTK's
own layout rather than guessed. The suite needs `xvfb-run` and `libXtst` — where
those are missing it is not registered, and on a headless machine it reports
`SKIP`. To leave it out explicitly:

```sh
meson test -C build --no-suite x11
```

## Portable build

Ubuntu does not package gtkmm-4.0 at all before 26.04, and ships exiv2 0.28
only from 25.10 — so on an older machine there is nothing to build against, and
a binary from a modern host will not start there either, because its glibc is
newer. `packaging/ubuntu22/` solves that with a static build: everything from
GTK4 upwards is linked into the executable, leaving only libc and libm dynamic.

```sh
docker build -f packaging/ubuntu22/Dockerfile -t pixview-static:jammy .
id=$(docker create pixview-static:jammy)
docker cp $id:/src/pixview/build-static/pixview ./pixview-portable
docker rm $id
```

The build runs inside Ubuntu 22.04, so the binary asks for `GLIBC_2.35` at the
newest and runs on that release and anything later. Verify it on a system that
has none of the libraries it was built against:

```sh
packaging/ubuntu22/smoke-test.sh ./pixview-portable /path/to/some/jpegs
```

One runtime dependency cannot be linked in, because it is data rather than
code: the shared MIME database (`/usr/share/mime`, Debian's
`shared-mime-info`). gdk-pixbuf identifies a file's format through GIO's
content-type lookup, and without that database every image is rejected as
unrecognised no matter how many loaders are compiled in. Every graphical system
already has it. Font configuration is read from the host's `/etc/fonts` for the
same reason.

The portable binary carries gdk-pixbuf's in-tree loaders — PNG, JPEG, GIF,
TIFF, BMP, ICO, ANI, PNM, TGA, XPM, XBM, ICNS, QTIF. WebP, SVG, HEIF, JXL and
AVIF come from loader modules that live outside gdk-pixbuf and are not part of
this build.

## Usage

```sh
./build/pixview /path/to/image.png
```

## Supported formats

PNG, JPEG, GIF, WebP, TIFF, BMP, SVG, HEIF, JXL, AVIF — anything supported by gdk-pixbuf.
