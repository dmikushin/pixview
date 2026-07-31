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
