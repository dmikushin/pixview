#pragma once
// Tags overlay UI.
//
// A semi-transparent panel shown on top of the image when tag-editing mode is
// active. Displays:
//   - All tags known to exist across the current directory (collect_dir_tags)
//     as chips. Each chip carries two independent controls:
//       * the label body toggles assignment of that tag to the current image;
//       * a narrow funnel button toggles the tag's membership in the
//         navigation filter.
//     Two separate buttons rather than one: a single click target cannot mean
//     both "tag this picture" and "show only pictures like this", and hiding
//     the second meaning behind a modifier key would make it undiscoverable.
//   - A text entry to type a brand-new tag and add it to the current image.
//   - A summary row, shown only while filtering, with the match count and a
//     button to clear the filter.
//
// Behavior:
//   - On activate(), loads the directory tag universe and the current image's
//     tags, then configures every chip to match.
//   - Toggling assignment immediately writes the new tag set to the file.
//   - Toggling the funnel only changes in-memory filter state and emits
//     signal_filter_changed(); navigation policy lives in AppWindow.
//   - Adding a new tag via Entry writes it to the file and inserts a fresh chip.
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

    // Tags currently selected for filtering. Empty means "no filter".
    const std::set<std::string>& filter_tags() const { return filter_tags_; }

    // Emitted whenever the filter set changes, so the window can re-evaluate
    // navigation and refresh its title.
    using FilterSignal = sigc::signal<void()>;
    FilterSignal signal_filter_changed() { return filter_changed_; }

    // Emitted with the affected path after tags were successfully written, so
    // the window can refresh its tag cache. Without this the filter would keep
    // matching against the tags a file had before the user edited them.
    using WriteSignal = sigc::signal<void(const std::string&)>;
    WriteSignal signal_tags_written() { return tags_written_; }

    // Drop the whole filter (also invoked by the summary row's Clear button).
    void clear_filter();

    // Show "N of M" in the summary row. The overlay cannot compute this itself
    // — only the window knows the file list — so the window pushes it in.
    void set_match_counts(int matching, int total);

private:
    // Both controls belonging to one tag, kept together so state changes made
    // from code can block the right handler and avoid re-entering it.
    struct Chip {
        Gtk::ToggleButton* assign = nullptr;
        Gtk::ToggleButton* funnel = nullptr;
        sigc::connection   assign_conn;
        sigc::connection   funnel_conn;
    };

    void build_ui();
    void load_dir_universe();
    void load_current_tags();
    void rebuild_chips();
    void add_chip(const std::string& tag, bool assigned, bool filtered);
    void on_chip_toggled(const Glib::ustring& tag, Gtk::ToggleButton* btn);
    void on_funnel_toggled(const Glib::ustring& tag, Gtk::ToggleButton* btn);
    void on_entry_activate();
    void update_filter_row();
    // Replace the hint line with an error for a few seconds. Without this a
    // failed write (read-only file, or a format exiv2 cannot write such as
    // BMP/GIF) silently reverts the chip and looks like a dead click.
    void report_write_failure();

    Gtk::Label     title_;
    Gtk::FlowBox   flow_;
    Gtk::Entry     entry_;
    Gtk::Label     hint_;
    Gtk::Box       filter_row_{Gtk::Orientation::HORIZONTAL, 8};
    Gtk::Label     filter_summary_;
    Gtk::Button    filter_clear_{"Clear"};
    sigc::connection hint_reset_;

    std::string current_path_;
    std::string dir_;
    bool        active_ = false;

    std::set<std::string>     dir_universe_;     // cached universe
    std::vector<std::string>  current_tags_;     // tags on current image
    std::set<std::string>     filter_tags_;      // tags selected for filtering
    std::map<Glib::ustring, Chip> chips_;
    int match_count_ = 0;
    int total_count_ = 0;

    FilterSignal filter_changed_;
    WriteSignal  tags_written_;
};

}  // namespace pixview
