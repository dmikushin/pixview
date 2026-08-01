#!/bin/bash
# Verify a portable pixview build on a clean Ubuntu 22.04 system.
#
# The point is not "does it compile" — that is already known by the time this
# runs — but "does the binary actually work on a machine that has none of the
# libraries it was built against". So the test runs in a bare ubuntu:22.04
# container: no GTK, no gtkmm, no exiv2, nothing but the base system, glibc 2.35
# and an Xvfb display.
#
# Two packages are installed on top of that base, and both are deliberate:
#
#   xvfb            — there has to be an X server to draw on.
#   shared-mime-info — the one runtime dependency that cannot be linked in,
#                      because it is data, not code. gdk-pixbuf identifies a
#                      file's format through GIO's content-type lookup, which
#                      reads /usr/share/mime/mime.cache. Without that database
#                      every image fails with "Couldn't recognize the image file
#                      format", however many loaders are compiled into the
#                      binary. Every graphical system has it; a scratch
#                      container does not.
#
# xdotool is used to inspect and drive the window, and is part of the harness
# rather than a dependency of pixview.
#
# What this proves:
#   1. The binary starts and maps a window — GTK, GDK and the X11 backend really
#      are inside it.
#   2. It decodes a real JPEG, so the gdk-pixbuf loaders are compiled in rather
#      than dlopen'd from a prefix that does not exist here.
#   3. The title carries the file name, the decoded pixel size and the index, so
#      the image was loaded and not merely a window created.
#   4. Right moves to the next image: key handling works against a real X
#      server, not only in the developer's session.
#
# Usage: smoke-test.sh <path-to-pixview-binary> <directory-with-images>
set -euo pipefail

binary="${1:?usage: smoke-test.sh <binary> <image-dir>}"
images="${2:?usage: smoke-test.sh <binary> <image-dir>}"

[ -x "$binary" ] || { echo "not executable: $binary" >&2; exit 1; }
[ -d "$images" ] || { echo "not a directory: $images" >&2; exit 1; }

docker run --rm \
    -v "$(readlink -f "$binary")":/opt/pixview:ro \
    -v "$(readlink -f "$images")":/opt/pics:ro \
    ubuntu:22.04 bash -uo pipefail -c '
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq >/dev/null 2>&1
    apt-get install -y -qq --no-install-recommends \
        xvfb xdotool shared-mime-info >/dev/null 2>&1

    fail=0
    check() {  # check <description>; reads the previous exit status
        if [ "$1" != 0 ]; then echo "FAIL: $2"; fail=$((fail + 1)); fi
    }

    echo "=== the target system ==="
    ldd --version | head -1
    echo "shared libraries the binary needs:"
    ldd /opt/pixview | sed "s/^/  /"

    # A writable copy: the mount is read-only and pixview watches its directory.
    mkdir -p /tmp/pics
    n=0
    for f in /opt/pics/*; do
        n=$((n + 1))
        cp "$f" "$(printf /tmp/pics/%02d.jpg $n)"
        [ "$n" -ge 3 ] && break
    done
    [ "$n" -ge 2 ] || { echo "need at least two images to test navigation"; exit 1; }

    Xvfb :99 -screen 0 1280x1024x24 >/dev/null 2>&1 &
    sleep 4
    export DISPLAY=:99

    /opt/pixview /tmp/pics/01.jpg >/tmp/pixview.out 2>&1 &
    app=$!
    sleep 8

    kill -0 $app 2>/dev/null
    check $? "the process is still alive after startup"
    if ! kill -0 $app 2>/dev/null; then
        echo "--- its output ---"; cat /tmp/pixview.out; exit 1
    fi

    # xdotool -Dname matches WM_NAME, but GTK4 publishes the real title in
    # _NET_WM_NAME (WM_NAME stays the application id), so the window has to be
    # picked by what getwindowname actually reports. Startup time varies a lot on
    # a software-rendered Xvfb, hence the polling rather than one long sleep.
    wid=""
    for _ in $(seq 1 20); do
        for w in $(xdotool search --name "." 2>/dev/null); do
            case "$(xdotool getwindowname "$w" 2>/dev/null)" in
                01.jpg*) wid="$w"; break;;
            esac
        done
        [ -n "$wid" ] && break
        sleep 1
    done
    [ -n "$wid" ]
    check $? "a window carrying the file name appeared"
    if [ -z "$wid" ]; then
        echo "--- all windows on the display ---"
        xdotool search --name "." 2>/dev/null | while read -r w; do
            echo "  [$w] $(xdotool getwindowname "$w" 2>/dev/null)"
        done
        echo "--- its output ---"; cat /tmp/pixview.out
        kill $app 2>/dev/null || true
        exit 1
    fi

    title=$(xdotool getwindowname "$wid")
    echo "title: $title"

    # The pixel size only appears once the image has actually been decoded, so
    # this is the loader check rather than a cosmetic one.
    # The separator between the dimensions is a multibyte "×", so the pattern
    # stays byte-agnostic instead of assuming one character there. It still
    # discriminates: a title without dimensions reads "01.jpg [1/3]" and has
    # nothing between the name and the index for these groups to match.
    echo "$title" | grep -qE "^01\.jpg .*[0-9]+.+[0-9]+ \[1/$n\]$"
    check $? "the title reports decoded pixel dimensions and the index"

    # windowfocus, not windowactivate: Xvfb runs without a window manager, so
    # nothing implements _NET_ACTIVE_WINDOW and activation is refused. Focus is
    # set directly instead, which is all the key press needs.
    xdotool windowfocus --sync "$wid"
    xdotool key --clearmodifiers --window "$wid" Right
    sleep 2
    title2=$(xdotool getwindowname "$wid")
    echo "after Right: $title2"
    echo "$title2" | grep -q "^02.jpg"
    check $? "Right moved to the second image"

    kill $app 2>/dev/null || true

    if [ "$fail" != 0 ]; then
        echo "$fail portability check(s) FAILED"
        echo "--- its output ---"; cat /tmp/pixview.out
        exit 1
    fi
    echo "OK: the portable binary runs on a bare Ubuntu 22.04"
'
