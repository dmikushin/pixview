# Portable pixview for old distributions.
#
# The problem: pixview needs GTK4 >= 4.12 APIs and exiv2 >= 0.28, and Ubuntu
# does not package gtkmm-4.0 at all before 26.04. Building on the target is
# therefore not an option, and building on a modern host is not either — its
# glibc is newer than the target's, so the binary would not start.
#
# The answer is a static build: everything from GTK4 upwards is linked into the
# executable, and the only shared dependencies left are the ones every X11
# desktop already has — libc, libstdc++, libX11/libxcb, libGL. The build runs
# inside Ubuntu 22.04 so the glibc symbols the binary asks for are the old ones,
# which keeps it runnable on 22.04 and anything newer.
#
# Versions mirror the developer's Arch host, so the portable binary behaves the
# same as the one built natively.
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV PREFIX=/opt/stack
ENV PKG_CONFIG_PATH=$PREFIX/lib/pkgconfig:$PREFIX/lib/x86_64-linux-gnu/pkgconfig
# The mm-stack looks for glibmm's code-generation helper with find_library(),
# which searches the compiler's own paths rather than pkg-config's. Without
# LIBRARY_PATH the archive is installed but invisible, and pangomm/gtkmm stop.
ENV LIBRARY_PATH=$PREFIX/lib
ENV PATH=$PREFIX/bin:$PATH
ENV LD_LIBRARY_PATH=$PREFIX/lib

# Toolchain plus the system-level libraries that stay dynamic (X11, GL) and the
# codec/-dev packages that ship a static archive we can link against.
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential git curl ca-certificates pkg-config cmake \
        ninja-build python3 python3-pip python3-setuptools gettext \
        zlib1g-dev libpng-dev libjpeg-turbo8-dev libtiff-dev libwebp-dev \
        libzstd-dev liblzma-dev libjbig-dev libdeflate-dev \
        libexpat1-dev libbrotli-dev libffi-dev libpcre2-dev libbz2-dev \
        libmount-dev libselinux1-dev libpixman-1-dev libsysprof-capture-4-dev \
        uuid-dev libdrm-dev libx11-dev libxext-dev libxi-dev libxrandr-dev libxcursor-dev \
        libxdamage-dev libxinerama-dev libxfixes-dev libxcomposite-dev \
        libxkbcommon-dev libxkbcommon-x11-dev libxrender-dev libxcb1-dev \
        libx11-xcb-dev libxcb-render0-dev libxcb-shm0-dev \
        libgl-dev libegl-dev libglib2.0-dev-bin desktop-file-utils \
    && rm -rf /var/lib/apt/lists/*

# jammy ships meson 0.61; glib and gtk4 need a far newer one.
RUN pip3 install --no-cache-dir "meson==1.7.0"

WORKDIR /src
COPY packaging/ubuntu22/build-stack.sh /usr/local/bin/build-stack
RUN chmod +x /usr/local/bin/build-stack

# Each layer is a separate component so a failure half-way does not throw away
# everything built before it.
# glib needs one patch to survive static linking.
#
# glib and gobject both register their initialiser with a plain
# __attribute__((constructor)). In a shared build the dynamic loader runs them
# in dependency order, so glib is always ready before gobject touches it. In a
# static link there is a single .init_array ordered by link order, gobject's
# initialiser lands first, and it creates quarks before glib_init() has built
# the quark table — the process dies in g_quark_init with
# "assertion failed: (quark_seq_id == 0)".
#
# Giving glib's constructor the first user-available priority restores exactly
# the ordering the loader would have enforced. Nothing else about glib changes.
RUN set -eux; \
    curl -sSL --retry 3 -o /tmp/glib.tar.xz \
        https://download.gnome.org/sources/glib/2.86/glib-2.86.2.tar.xz; \
    mkdir -p /src/glib; \
    tar xf /tmp/glib.tar.xz --strip-components=1 -C /src/glib; \
    rm -f /tmp/glib.tar.xz; \
    sed -i 's/^G_DEFINE_CONSTRUCTOR(glib_init_ctor)$/static void __attribute__((constructor(101))) glib_init_ctor (void);/' \
        /src/glib/glib/glib-init.c; \
    grep -q 'constructor(101)' /src/glib/glib/glib-init.c; \
    meson setup /src/glib/_build /src/glib --prefix=$PREFIX --libdir=lib \
        --buildtype=release --default-library=static --prefer-static \
        -Dc_args=-fPIC -Dcpp_args=-fPIC \
        -Dtests=false -Dintrospection=disabled -Dman-pages=disabled \
        -Dglib_debug=disabled -Dselinux=disabled -Dlibmount=disabled \
        -Dsysprof=disabled -Ddocumentation=false; \
    meson compile -C /src/glib/_build; \
    meson install -C /src/glib/_build; \
    rm -rf /src/glib
RUN build-stack graphene  https://download.gnome.org/sources/graphene/1.10/graphene-1.10.8.tar.xz \
        -Dtests=false -Dinstalled_tests=false -Dintrospection=disabled \
        -Dgobject_types=true
RUN build-stack fribidi   https://github.com/fribidi/fribidi/releases/download/v1.0.16/fribidi-1.0.16.tar.xz \
        -Ddocs=false -Dtests=false -Dbin=false
RUN build-stack freetype  https://downloads.sourceforge.net/freetype/freetype-2.13.3.tar.xz \
        -Dbrotli=enabled -Dbzip2=enabled -Dpng=enabled -Dzlib=system
# --sysconfdir=/etc, not the prefix: font configuration is host data, like the
# MIME database. Pointed at /opt/stack/etc the binary would find no fonts.conf
# on the target and initialise fontconfig with nothing, so no text would render.
RUN build-stack fontconfig https://www.freedesktop.org/software/fontconfig/release/fontconfig-2.15.0.tar.xz \
        --sysconfdir=/etc \
        -Dtests=disabled -Dtools=disabled -Ddoc=disabled -Dcache-build=disabled
RUN build-stack harfbuzz  https://github.com/harfbuzz/harfbuzz/releases/download/10.4.0/harfbuzz-10.4.0.tar.xz \
        -Dtests=disabled -Ddocs=disabled -Dutilities=disabled \
        -Dintrospection=disabled -Dfreetype=enabled -Dglib=enabled -Dcairo=disabled
RUN build-stack cairo     https://cairographics.org/releases/cairo-1.18.4.tar.xz \
        -Dtests=disabled -Dxlib=enabled -Dxcb=enabled -Dfreetype=enabled \
        -Dfontconfig=enabled -Dpng=enabled -Dzlib=enabled -Dglib=enabled \
        -Dspectre=disabled -Dsymbol-lookup=disabled
# harfbuzz has to see cairo to expose hb-cairo, which pango wants.
RUN build-stack harfbuzz  https://github.com/harfbuzz/harfbuzz/releases/download/10.4.0/harfbuzz-10.4.0.tar.xz \
        -Dtests=disabled -Ddocs=disabled -Dutilities=disabled \
        -Dintrospection=disabled -Dfreetype=enabled -Dglib=enabled -Dcairo=enabled
RUN build-stack pango     https://download.gnome.org/sources/pango/1.56/pango-1.56.1.tar.xz \
        -Dintrospection=disabled -Dbuild-testsuite=false -Dbuild-examples=false \
        -Ddocumentation=false -Dfontconfig=enabled -Dfreetype=enabled -Dcairo=enabled
# The image loaders have to be part of the binary. Left as modules they would be
# dlopen'd from a path that does not exist on the target, and every format would
# fail to load.
#
# glycin has to be turned off explicitly: 2.44 auto-enables it on Linux, which
# makes the dependency mandatory, and it is a Rust component outside this stack.
# With it off the classic png/jpeg/gif/tiff loaders come back on, and "others"
# adds the remaining in-tree ones (bmp, ico, pnm, tga, xpm, xbm, icns, qtif).
# Formats that live outside gdk-pixbuf entirely — WebP, SVG, HEIF, JXL, AVIF —
# are loader modules of their own and are simply not available in this build.
RUN build-stack gdk-pixbuf https://download.gnome.org/sources/gdk-pixbuf/2.44/gdk-pixbuf-2.44.4.tar.xz \
        -Dglycin=disabled \
        -Dbuiltin_loaders=png,jpeg,gif,tiff,bmp,ico,ani,pnm,xpm,xbm,tga,icns,qtif \
        -Dpng=enabled -Djpeg=enabled -Dtiff=enabled \
        -Dintrospection=disabled -Dman=false -Dtests=false \
        -Dinstalled_tests=false -Ddocumentation=false -Dothers=enabled
RUN build-stack libepoxy  https://github.com/anholt/libepoxy/archive/refs/tags/1.5.10.tar.gz \
        -Dtests=false -Dglx=yes -Degl=yes -Dx11=true
# GTK4 is the one component that will not build statically as shipped, for two
# reasons, both fixed by a one-word substitution that changes no arguments:
#
#   * its main target is declared with shared_library(), which ignores
#     --default-library, so no static archive is ever installed and the shared
#     one fails to link against the distribution's non-PIC static archives;
#     library() is the same call that honours the option.
#   * the "file" print backend is a shared_module() that upstream states cannot
#     be disabled. In a static build a dlopen'd module is dead weight — nothing
#     could load it from a prefix that does not exist on the target — so it is
#     built as an archive instead, which keeps the rest of the build (including
#     the GTK_PRINT_BACKENDS define it sets) intact.
#
# Everything else in this stack — including the whole C++ binding layer —
# respects --default-library and needs no patching.
RUN set -eux; \
    curl -sSL --retry 3 -o /tmp/gtk.tar.xz \
        https://download.gnome.org/sources/gtk/4.18/gtk-4.18.6.tar.xz; \
    mkdir -p /src/gtk4; \
    tar xf /tmp/gtk.tar.xz --strip-components=1 -C /src/gtk4; \
    rm -f /tmp/gtk.tar.xz; \
    sed -i 's/^libgtk = shared_library(/libgtk = library(/' /src/gtk4/gtk/meson.build; \
    grep -q '^libgtk = library(' /src/gtk4/gtk/meson.build; \
    sed -i "s/^shared_module('printbackend-file',/static_library('printbackend-file',/" \
        /src/gtk4/modules/printbackends/meson.build; \
    grep -q "^static_library('printbackend-file'," /src/gtk4/modules/printbackends/meson.build; \
    meson setup /src/gtk4/_build /src/gtk4 --prefix=$PREFIX --libdir=lib \
        --buildtype=release --default-library=static --prefer-static \
        -Dc_args=-fPIC -Dcpp_args=-fPIC \
        -Dx11-backend=true -Dwayland-backend=false -Dbroadway-backend=false \
        -Dvulkan=disabled -Dmedia-gstreamer=disabled -Dprint-cups=disabled \
        -Dbuild-demos=false -Dbuild-testsuite=false -Dbuild-examples=false \
        -Dbuild-tests=false -Dintrospection=disabled -Ddocumentation=false \
        -Dman-pages=false -Dcloudproviders=disabled -Dsysprof=disabled \
        -Dtracker=disabled -Dcolord=disabled -Df16c=disabled; \
    meson compile -C /src/gtk4/_build; \
    meson install -C /src/gtk4/_build; \
    rm -rf /src/gtk4
RUN build-stack libsigc++ https://download.gnome.org/sources/libsigc++/3.6/libsigc++-3.6.0.tar.xz \
        -Dbuild-examples=false -Dvalidation=false -Dbuild-documentation=false
RUN build-stack glibmm    https://download.gnome.org/sources/glibmm/2.84/glibmm-2.84.0.tar.xz \
        -Dbuild-examples=false -Dbuild-documentation=false -Dmaintainer-mode=false
RUN build-stack cairomm   https://cairographics.org/releases/cairomm-1.18.0.tar.xz \
        -Dbuild-examples=false -Dbuild-tests=false -Dbuild-documentation=false
RUN build-stack pangomm   https://download.gnome.org/sources/pangomm/2.56/pangomm-2.56.1.tar.xz \
        -Dbuild-documentation=false
RUN build-stack gtkmm     https://download.gnome.org/sources/gtkmm/4.18/gtkmm-4.18.0.tar.xz \
        -Dbuild-demos=false -Dbuild-tests=false -Dbuild-documentation=false

# exiv2 is cmake, not meson, so it gets its own recipe.
RUN curl -sSL -o /tmp/exiv2.tar.gz \
        https://github.com/Exiv2/exiv2/archive/refs/tags/v0.28.5.tar.gz \
    && mkdir -p /src/exiv2 && tar xf /tmp/exiv2.tar.gz -C /src/exiv2 --strip-components=1 \
    && cmake -S /src/exiv2 -B /src/exiv2/build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=$PREFIX -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SHARED_LIBS=OFF -DEXIV2_ENABLE_XMP=ON -DEXIV2_ENABLE_BROTLI=ON \
        -DEXIV2_ENABLE_INIH=OFF -DEXIV2_BUILD_SAMPLES=OFF \
        -DEXIV2_BUILD_EXIV2_COMMAND=OFF -DEXIV2_ENABLE_NLS=OFF \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    && cmake --build /src/exiv2/build --target install \
    && rm -rf /src/exiv2 /tmp/exiv2.tar.gz

COPY . /src/pixview
WORKDIR /src/pixview
RUN rm -rf build-static && \
    meson setup build-static --prefer-static --default-library=static \
        -Dbuildtype=release -Dcpp_link_args="-static-libgcc -static-libstdc++" && \
    meson compile -C build-static pixview
