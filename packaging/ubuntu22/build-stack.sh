#!/bin/bash
# Fetch, configure and install one meson component into $PREFIX as a static
# library. Kept in one place so every component in the Dockerfile is built with
# the same flags — mixing shared and static in this stack produces link errors
# that are painful to attribute.
set -euo pipefail

name="$1"; url="$2"; shift 2

work="/src/$name"
rm -rf "$work"
mkdir -p "$work"

echo ">>> $name: $url"
# Download to a file rather than piping: tar only auto-detects the compression
# format when it can seek, so a piped .tar.xz makes it demand an explicit -J.
tarball="/tmp/$name.tar"
curl -sSL --retry 3 -o "$tarball" "$url"
tar xf "$tarball" --strip-components=1 -C "$work"
rm -f "$tarball"

meson setup "$work/_build" "$work" \
    --prefix="$PREFIX" \
    --libdir=lib \
    --buildtype=release \
    --default-library=static \
    --prefer-static \
    -Dc_args="-fPIC" \
    -Dcpp_args="-fPIC" \
    "$@"

meson compile -C "$work/_build"
meson install -C "$work/_build"

# The sources are large and there is no reason to keep them in the image.
rm -rf "$work"
