#pragma once
#include <gtkmm.h>
#include "image_view.hpp"
#include "image_list.hpp"
#include "thumbnail_view.hpp"
#include "tags_overlay.hpp"
#include "image_tags.hpp"

class AppWindow : public Gtk::ApplicationWindow {
public:
    AppWindow();
    // Cancels the pending title-restore timeout: Glib::signal_timeout()
    // lambdas are not tracked by sigc::trackable, so a timer capturing `this`
    // would fire on a destroyed window.
    ~AppWindow() override;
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
    // Move the current image to the trash and show the next one. Trash rather
    // than unlink: Del is a single keypress, and a mis-press must stay
    // recoverable.
    void delete_current();
    // Step to the next/previous image, honouring the tag filter when one is
    // set. Reports in the title when the filter matches nothing further, so a
    // dead arrow key never looks like a freeze.
    void navigate_step(bool forward);
    void on_filter_changed();
    bool filter_active() const { return !tags_overlay_.filter_tags().empty(); }
    void flash_title(const std::string& message);

    ImageView image_view_;
    ImageList image_list_;

    Glib::RefPtr<Gio::FileMonitor> file_monitor_;

    Gtk::Stack stack_;
    Gtk::Overlay overlay_;
    ThumbnailView thumbnail_view_;
    bool thumbnails_visible_ = false;
    bool fullscreen_ = false;

    pixview::TagsOverlay tags_overlay_;
    // Per-file tags, so filtered navigation does not re-read metadata from
    // disk on every arrow press.
    pixview::TagCache tag_cache_;
    sigc::connection title_restore_;
};
