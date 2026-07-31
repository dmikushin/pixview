#pragma once
#include <gtkmm.h>
#include "image_view.hpp"
#include "image_list.hpp"
#include "thumbnail_view.hpp"
#include "tags_overlay.hpp"

class AppWindow : public Gtk::ApplicationWindow {
public:
    AppWindow();
    void open_file(const std::string& path);

private:
    void setup_key_controller();
    bool on_key_pressed(guint keyval, guint keycode, Gdk::ModifierType state);

    void navigate(bool changed);
    void update_title();
    void show_thumbnails();
    void hide_thumbnails();
    void save_crop(Glib::RefPtr<Gdk::Pixbuf> cropped);
    void copy_path_to_clipboard();
    void watch_current_file();

    void toggle_tags_overlay();

    ImageView image_view_;
    ImageList image_list_;

    Glib::RefPtr<Gio::FileMonitor> file_monitor_;

    Gtk::Stack stack_;
    Gtk::Overlay overlay_;
    ThumbnailView thumbnail_view_;
    bool thumbnails_visible_ = false;
    bool fullscreen_ = false;

    pixview::TagsOverlay tags_overlay_;
};
