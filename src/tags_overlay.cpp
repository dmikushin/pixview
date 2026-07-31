#include "tags_overlay.hpp"
#include "image_tags.hpp"
#include <algorithm>
#include <cctype>

namespace pixview {

namespace {
const char* kHintText =
    "Enter = add  •  click chip to toggle  •  Esc to close";
}  // namespace

TagsOverlay::TagsOverlay() : Gtk::Box(Gtk::Orientation::VERTICAL) {
    build_ui();
    set_visible(false);
}

TagsOverlay::~TagsOverlay() {
    hint_reset_.disconnect();
}

void TagsOverlay::build_ui() {
    // Match pixdialog's Tokyo Night palette: panel at 88% opacity.
    auto css = Gtk::CssProvider::create();
    css->load_from_string(R"(
        .tags-panel {
            background-color: rgba(28, 31, 48, 0.90);
            padding: 18px;
            border-radius: 8px;
        }
        .tags-title {
            color: #c0caf5;
            font-size: 14pt;
            font-weight: bold;
            margin-bottom: 10px;
        }
        .tags-hint {
            color: #9aa5ce;
            font-size: 10pt;
            margin-top: 8px;
        }
        .tags-error {
            color: #f7768e;
        }
        .tag-chip {
            background-color: rgba(65, 72, 104, 0.8);
            color: #c0caf5;
            border-radius: 14px;
            padding: 6px 12px;
            border: 1px solid #565f89;
        }
        .tag-chip:checked {
            background-color: rgba(187, 154, 247, 0.85);
            color: #1a1b26;
            border-color: #bb9af7;
        }
        .tag-entry {
            background-color: rgba(22, 24, 38, 0.95);
            color: #c0caf5;
            border-radius: 6px;
            padding: 6px 10px;
        }
    )");
    Gtk::StyleContext::add_provider_for_display(
        Gdk::Display::get_default(), css,
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    add_css_class("tags-panel");
    set_margin(20);
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::FILL);
    set_size_request(380, -1);

    title_.set_text("Tags");
    title_.add_css_class("tags-title");
    title_.set_halign(Gtk::Align::START);
    append(title_);

    flow_.set_selection_mode(Gtk::SelectionMode::NONE);
    flow_.set_homogeneous(false);
    flow_.set_min_children_per_line(1);
    flow_.set_max_children_per_line(3);
    flow_.set_column_spacing(6);
    flow_.set_row_spacing(6);
    flow_.set_hexpand(true);
    flow_.set_vexpand(true);
    append(flow_);

    entry_.set_placeholder_text("New tag…");
    entry_.add_css_class("tag-entry");
    entry_.signal_activate().connect(
        sigc::mem_fun(*this, &TagsOverlay::on_entry_activate));
    append(entry_);

    hint_.set_text(kHintText);
    hint_.add_css_class("tags-hint");
    hint_.set_halign(Gtk::Align::START);
    append(hint_);
}

void TagsOverlay::activate(const std::string& current_path,
                            const std::string& dir) {
    current_path_ = current_path;
    dir_ = dir;
    active_ = true;

    load_current_tags();
    load_dir_universe();
    rebuild_chips();
    set_visible(true);
    entry_.grab_focus();
}

void TagsOverlay::deactivate() {
    active_ = false;
    set_visible(false);
    // Drop cached state so the next activation is clean.
    chip_for_tag_.clear();
    connection_for_tag_.clear();
}

void TagsOverlay::set_current_path(const std::string& current_path) {
    current_path_ = current_path;
    if (!active_) return;
    load_current_tags();
    rebuild_chips();
    // rebuild_chips() destroys the chip widgets, which drops focus if it was on
    // one of them. Put it back in the entry so the user can keep flipping
    // through images and typing new tags without reaching for the mouse.
    entry_.grab_focus();
}

void TagsOverlay::load_dir_universe() {
    dir_universe_ = collect_dir_tags(dir_);
}

void TagsOverlay::load_current_tags() {
    current_tags_ = read_tags(current_path_);
}

void TagsOverlay::rebuild_chips() {
    // Drop all chips. remove_all() destroys the child widgets.
    flow_.remove_all();
    chip_for_tag_.clear();
    connection_for_tag_.clear();

    std::set<std::string> current_set(current_tags_.begin(), current_tags_.end());

    // Render the union: a tag assigned only to the current image must still be
    // visible even if no other image in the directory carries it. Enforcing the
    // invariant here (rather than in load_dir_universe) keeps it true no matter
    // which of the loaders ran last.
    std::set<std::string> shown = dir_universe_;
    shown.insert(current_set.begin(), current_set.end());

    for (auto& tag : shown) {
        add_chip(tag, current_set.count(tag) > 0);
    }
}

void TagsOverlay::add_chip(const std::string& tag, bool assigned) {
    auto btn = Gtk::make_managed<Gtk::ToggleButton>(tag);
    btn->add_css_class("tag-chip");
    btn->set_active(assigned);

    Glib::ustring utag(tag);
    auto conn = btn->signal_toggled().connect(
        [this, utag, btn]() { on_chip_toggled(utag, btn); });

    flow_.append(*btn);
    chip_for_tag_[utag] = btn;
    connection_for_tag_[utag] = conn;
}

void TagsOverlay::report_write_failure() {
    hint_reset_.disconnect();
    hint_.set_text("Could not write tags to this file");
    hint_.add_css_class("tags-error");
    hint_reset_ = Glib::signal_timeout().connect_seconds([this]() {
        hint_.remove_css_class("tags-error");
        hint_.set_text(kHintText);
        return false;
    }, 4);
}

void TagsOverlay::on_chip_toggled(const Glib::ustring& tag,
                                   Gtk::ToggleButton* btn) {
    bool now_assigned = btn->get_active();
    std::set<std::string> set(current_tags_.begin(), current_tags_.end());
    if (now_assigned) set.emplace(tag.raw());
    else              set.erase(tag.raw());
    current_tags_ = {set.begin(), set.end()};

    if (!write_tags(current_path_, current_tags_)) {
        // Revert the toggle if write failed: the UI must reflect reality.
        // Block the connection while we set_active() so we don't recurse.
        auto it = connection_for_tag_.find(tag);
        if (it != connection_for_tag_.end()) {
            it->second.block(true);
            btn->set_active(!now_assigned);
            it->second.block(false);
        }
        if (now_assigned) set.erase(tag.raw());
        else              set.emplace(tag.raw());
        current_tags_ = {set.begin(), set.end()};
        report_write_failure();
    }
}

void TagsOverlay::on_entry_activate() {
    auto text = entry_.get_text();
    entry_.set_text("");

    // Trim surrounding whitespace: a stray space would otherwise create a
    // distinct tag that looks identical to an existing one in the UI.
    std::string tag = text.raw();
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    tag.erase(tag.begin(), std::find_if(tag.begin(), tag.end(), not_space));
    tag.erase(std::find_if(tag.rbegin(), tag.rend(), not_space).base(), tag.end());
    if (tag.empty()) return;

    std::set<std::string> set(current_tags_.begin(), current_tags_.end());
    if (set.count(tag)) return;  // already on this image, nothing to do

    set.emplace(tag);
    current_tags_ = {set.begin(), set.end()};

    if (!write_tags(current_path_, current_tags_)) {
        // Don't update UI if we couldn't persist.
        set.erase(tag);
        current_tags_ = {set.begin(), set.end()};
        report_write_failure();
        return;
    }

    dir_universe_.insert(tag);
    // The tag may already have a chip (present elsewhere in the directory but
    // not on this image); in that case just check it instead of adding a
    // duplicate. Block the handler so set_active() doesn't re-enter the write.
    auto it = chip_for_tag_.find(Glib::ustring(tag));
    if (it != chip_for_tag_.end()) {
        auto conn = connection_for_tag_.find(Glib::ustring(tag));
        if (conn != connection_for_tag_.end()) conn->second.block(true);
        it->second->set_active(true);
        if (conn != connection_for_tag_.end()) conn->second.block(false);
        return;
    }
    add_chip(tag, true);
}

}  // namespace pixview
