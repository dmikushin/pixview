project('pixview', 'cpp',
  version : '0.1.0',
  default_options : ['cpp_std=c++17', 'warning_level=2'])

gtkmm = dependency('gtkmm-4.0', version : '>=4.0')
gdkpixbuf = dependency('gdk-pixbuf-2.0')
exiv2 = dependency('exiv2', version : '>=0.28')

sources = files(
  'src/main.cpp',
  'src/app_window.cpp',
  'src/image_view.cpp',
  'src/image_list.cpp',
  'src/thumbnail_view.cpp',
  'src/image_tags.cpp',
  'src/tags_overlay.cpp',
)

executable('pixview', sources,
  dependencies : [gtkmm, gdkpixbuf, exiv2],
  install : true)

# Open dialog utility
dialog_sources = files(
  'src/opendialog/main.cpp',
  'src/opendialog/dialog_window.cpp',
)

executable('pixdialog', dialog_sources,
  dependencies : [gtkmm, gdkpixbuf],
  install : true)

# Desktop file
install_data('data/pixview.desktop',
  install_dir : get_option('datadir') / 'applications')

# Icons
icon_sizes = ['48x48', '128x128', '256x256']
foreach size : icon_sizes
  install_data('data/icons/hicolor' / size / 'apps/pixview.png',
    install_dir : get_option('datadir') / 'icons/hicolor' / size / 'apps')
endforeach
install_data('data/icons/hicolor/scalable/apps/pixview.svg',
  install_dir : get_option('datadir') / 'icons/hicolor/scalable/apps')

# Formal verification for the tag storage layer.
# The test creates real JPEGs via gdk-pixbuf, exercises the XMP/IPTC
# round-trip, and asserts the contracts documented in image_tags.hpp.
test('image_tags_contracts',
  executable('test_image_tags',
    'test/test_image_tags.cpp',
    'src/image_tags.cpp',
    include_directories : include_directories('src'),
    dependencies : [gtkmm, gdkpixbuf, exiv2]))

# Workflow-level check: create a tag on one image, navigate to the next, and
# assert the tag is still offered for one-click assignment. Covers the state
# transitions TagsOverlay performs, without needing a display.
test('tag_workflow',
  executable('test_tag_workflow',
    'test/test_tag_workflow.cpp',
    'src/image_tags.cpp',
    include_directories : include_directories('src'),
    dependencies : [gtkmm, gdkpixbuf, exiv2]))

# Deletion navigation: removing the current image must land on the next one,
# wrap at the end, and report when the directory has been emptied.
test('delete_nav',
  executable('test_delete_nav',
    'test/test_delete_nav.cpp',
    'src/image_list.cpp',
    include_directories : include_directories('src'),
    dependencies : [gtkmm, gdkpixbuf]))

# Tag-filtered navigation: arrows must land on the next image carrying one of
# the selected tags, wrap around, and stay put when nothing else matches.
test('filter_nav',
  executable('test_filter_nav',
    'test/test_filter_nav.cpp',
    'src/image_tags.cpp',
    'src/image_list.cpp',
    include_directories : include_directories('src'),
    dependencies : [gtkmm, gdkpixbuf, exiv2]))

# UI-level check of the tags panel and the navigation filter. Runs the real
# AppWindow and feeds it genuine X11 input via XTEST, so the key routing and the
# chip/funnel handlers are exercised the way a user exercises them.
#
# It needs a display, so it lives in its own 'x11' suite and is launched inside a
# private Xvfb — never on the developer's session, where it would steal the
# pointer. Without xvfb-run or libXtst the suite is simply not registered, and
# the binary itself exits 77 (meson SKIP) if it ever runs without DISPLAY.
xtst = dependency('xtst', required : false)
x11 = dependency('x11', required : false)
xvfb_run = find_program('xvfb-run', required : false)

if xtst.found() and x11.found() and xvfb_run.found()
  test_ui_tags = executable('test_ui_tags',
    'test/test_ui_tags.cpp',
    'src/app_window.cpp',
    'src/image_view.cpp',
    'src/image_list.cpp',
    'src/thumbnail_view.cpp',
    'src/image_tags.cpp',
    'src/tags_overlay.cpp',
    include_directories : include_directories('src'),
    dependencies : [gtkmm, gdkpixbuf, exiv2, xtst, x11])

  test('ui_tags', xvfb_run,
    args : ['-a', '--server-args=-screen 0 1280x1024x24', test_ui_tags],
    suite : 'x11',
    timeout : 180,
    # GTK and its loaders keep global caches alive for the process lifetime, so
    # LeakSanitizer would drown this test in library-owned allocations. The tag
    # storage layer — the code this project actually owns — is still leak-checked
    # by the four headless tests above.
    env : {'ASAN_OPTIONS' : 'detect_leaks=0',
           'GDK_BACKEND' : 'x11',
           'GSETTINGS_BACKEND' : 'memory',
           'NO_AT_BRIDGE' : '1'})
endif
