#pragma once
// Tags overlay UI.
//
// A semi-transparent panel shown on top of the image when tag-editing mode is
// active. Displays:
//   - All tags known to exist across the current directory (collect_dir_tags)
//     as toggle chips. Pressed = assigned to the current image.
//   - A text entry to type a brand-new tag and add it to the current image.
//
// Behavior:
//   - On show(), loads the directory tag universe and the current image's tags,
//     then configures every chip's active state to match the current set.
//   - Toggling a chip immediately writes the new tag set to the file.
//   - Adding a new tag via Entry writes it to the file and inserts a fresh chip
//     into the flow so it can be toggled on/off later.
//
// Tags are written via image_tags.cpp (XMP dc.subject + IPTC Keywords).

#include <gtkmm.h>
#include <string>
#include <vector>
#include <set>
#include <map>

namespace pixview {

// Gtk::Widget already derives from sigc::trackable (virtually), so the
// signal connections are auto-disconnected when the widget is destroyed.
class TagsOverlay : public Gtk::Box {
public:
    TagsOverlay();
    // Cancels the pending hint-reset timeout. Glib::signal_timeout() lambdas
    // are not tracked by sigc::trackable, so a timer capturing `this` would
    // fire on a destroyed object if the window closes within the timeout.
    ~TagsOverlay() override;

    // Show the panel and refresh its state from `current_path`.
    // `dir` is used to collect the tag universe; passing the directory avoids
    // rescanning on every keystroke.
    void activate(const std::string& current_path, const std::string& dir);
    void deactivate();

    // Update the tag chips to reflect a different current image, keeping the
    // directory tag universe cached. Called when the user navigates while the
    // overlay is open.
    void set_current_path(const std::string& current_path);

    bool active() const { return active_; }

    // True when the "new tag" field is empty. The window's key handler uses
    // this to decide whether Left/Right mean "previous/next image" or
    // "move the text cursor": stealing the arrows while the user is mid-word
    // would make the field impossible to edit.
    bool entry_is_empty() const { return entry_.get_text_length() == 0; }

private:
    void build_ui();
    void load_dir_universe();
    void load_current_tags();
    void rebuild_chips();
    void add_chip(const std::string& tag, bool assigned);
    void on_chip_toggled(const Glib::ustring& tag, Gtk::ToggleButton* btn);
    void on_entry_activate();
    // Replace the hint line with an error for a few seconds. Without this a
    // failed write (read-only file, or a format exiv2 cannot write such as
    // BMP/GIF) silently reverts the chip and looks like a dead click.
    void report_write_failure();

    Gtk::Label     title_;
    Gtk::FlowBox   flow_;
    Gtk::Entry     entry_;
    Gtk::Label     hint_;
    sigc::connection hint_reset_;

    std::string current_path_;
    std::string dir_;
    bool        active_ = false;

    std::set<std::string>     dir_universe_;     // cached universe
    std::vector<std::string>  current_tags_;     // tags on current image
    // Tag → chip widget, so toggling state from code doesn't double-add.
    std::map<Glib::ustring, Gtk::ToggleButton*> chip_for_tag_;
    // Tag → blocker scope guard, used to suppress the signal when reverting
    // a failed write. ToggledButton::set_active() emits toggled, which would
    // re-enter on_chip_toggled and recurse.
    std::map<Glib::ustring, sigc::connection> connection_for_tag_;
};

}  // namespace pixview
