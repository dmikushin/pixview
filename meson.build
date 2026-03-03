project('pixview', 'cpp',
  version : '0.1.0',
  default_options : ['cpp_std=c++17', 'warning_level=2'])

gtkmm = dependency('gtkmm-4.0', version : '>=4.0')
gdkpixbuf = dependency('gdk-pixbuf-2.0')

sources = files(
  'src/main.cpp',
  'src/app_window.cpp',
  'src/image_view.cpp',
  'src/image_list.cpp',
  'src/thumbnail_view.cpp',
)

executable('pixview', sources,
  dependencies : [gtkmm, gdkpixbuf],
  install : true)
