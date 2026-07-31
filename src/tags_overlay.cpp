#include "tags_overlay.hpp"
#include "image_tags.hpp"
#include <algorithm>
#include <cctype>

namespace pixview {

namespace {
const char* kHintText =
    "Enter = add  •  chip = tag this image  •  ⌕ = filter  •  Esc to close";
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
            border-radius: 0 14px 14px 0;
            padding: 6px 12px;
            border: 1px solid #565f89;
            border-left: none;
        }
        .tag-chip:checked {
            background-color: rgba(187, 154, 247, 0.85);
            color: #1a1b26;
            border-color: #bb9af7;
        }
        .tag-funnel {
            background-color: rgba(65, 72, 104, 0.8);
            color: #7f88ab;
            border-radius: 14px 0 0 14px;
            padding: 6px 6px 6px 10px;
            border: 1px solid #565f89;
            border-right: none;
            font-size: 9pt;
        }
        .tag-funnel:checked {
            background-color: rgba(122, 162, 247, 0.9);
            color: #1a1b26;
            border-color: #7aa2f7;
        }
        .filter-summary {
            color: #7aa2f7;
            font-size: 10pt;
        }
        .filter-clear {
            background-color: rgba(65, 72, 104, 0.85);
            color: #c0caf5;
            border-radius: 6px;
            padding: 2px 10px;
            font-size: 9pt;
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

    // Filter summary: only meaningful while a filter is on, so it stays hidden
    // otherwise instead of showing a permanently empty row.
    filter_summary_.add_css_class("filter-summary");
    filter_summary_.set_halign(Gtk::Align::START);
    filter_summary_.set_hexpand(true);
    filter_clear_.add_css_class("filter-clear");
    filter_clear_.signal_clicked().connect(
        sigc::mem_fun(*this, &TagsOverlay::clear_filter));
    filter_row_.append(filter_summary_);
    filter_row_.append(filter_clear_);
    filter_row_.set_visible(false);
    append(filter_row_);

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
    // Drop cached chip pointers; the filter itself deliberately survives so
    // the user can browse the filtered subset with the panel closed.
    chips_.clear();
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
    chips_.clear();

    std::set<std::string> current_set(current_tags_.begin(), current_tags_.end());

    // Render the union: a tag assigned only to the current image must still be
    // visible even if no other image in the directory carries it. Enforcing the
    // invariant here (rather than in load_dir_universe) keeps it true no matter
    // which of the loaders ran last. Filter tags join the union too, so a
    // filtered tag never vanishes from the panel while it is still in effect.
    std::set<std::string> shown = dir_universe_;
    shown.insert(current_set.begin(), current_set.end());
    shown.insert(filter_tags_.begin(), filter_tags_.end());

    for (auto& tag : shown) {
        add_chip(tag, current_set.count(tag) > 0, filter_tags_.count(tag) > 0);
    }
    update_filter_row();
}

void TagsOverlay::add_chip(const std::string& tag, bool assigned, bool filtered) {
    // One visual chip, two controls: funnel (filter) on the left, label
    // (assignment) on the right. The CSS rounds only the outer corners so the
    // pair reads as a single pill.
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL);

    auto* funnel = Gtk::make_managed<Gtk::ToggleButton>("⌕");
    funnel->add_css_class("tag-funnel");
    funnel->set_active(filtered);
    funnel->set_tooltip_text("Show only images with this tag");

    auto* assign = Gtk::make_managed<Gtk::ToggleButton>(tag);
    assign->add_css_class("tag-chip");
    assign->set_active(assigned);
    assign->set_tooltip_text("Assign this tag to the current image");

    Glib::ustring utag(tag);
    Chip chip;
    chip.funnel = funnel;
    chip.assign = assign;
    chip.funnel_conn = funnel->signal_toggled().connect(
        [this, utag, funnel]() { on_funnel_toggled(utag, funnel); });
    chip.assign_conn = assign->signal_toggled().connect(
        [this, utag, assign]() { on_chip_toggled(utag, assign); });

    box->append(*funnel);
    box->append(*assign);
    flow_.append(*box);
    chips_[utag] = chip;
}

void TagsOverlay::on_funnel_toggled(const Glib::ustring& tag,
                                     Gtk::ToggleButton* btn) {
    if (btn->get_active()) filter_tags_.insert(tag.raw());
    else                   filter_tags_.erase(tag.raw());
    filter_changed_.emit();
    update_filter_row();
}

void TagsOverlay::clear_filter() {
    if (filter_tags_.empty()) return;
    filter_tags_.clear();
    // Untick every funnel without re-entering on_funnel_toggled.
    for (auto& [tag, chip] : chips_) {
        if (!chip.funnel || !chip.funnel->get_active()) continue;
        chip.funnel_conn.block(true);
        chip.funnel->set_active(false);
        chip.funnel_conn.block(false);
    }
    filter_changed_.emit();
    update_filter_row();
}

void TagsOverlay::set_match_counts(int matching, int total) {
    match_count_ = matching;
    total_count_ = total;
    update_filter_row();
}

void TagsOverlay::update_filter_row() {
    if (filter_tags_.empty()) {
        filter_row_.set_visible(false);
        return;
    }
    std::string text = "Filter: " + std::to_string(filter_tags_.size()) +
                       (filter_tags_.size() == 1 ? " tag" : " tags");
    if (total_count_ > 0) {
        text += "  ·  " + std::to_string(match_count_) + " of " +
                std::to_string(total_count_) + " images";
    }
    filter_summary_.set_text(text);
    filter_row_.set_visible(true);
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
        auto it = chips_.find(tag);
        if (it != chips_.end()) {
            it->second.assign_conn.block(true);
            btn->set_active(!now_assigned);
            it->second.assign_conn.block(false);
        }
        if (now_assigned) set.erase(tag.raw());
        else              set.emplace(tag.raw());
        current_tags_ = {set.begin(), set.end()};
        report_write_failure();
        return;
    }
    tags_written_.emit(current_path_);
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
    tags_written_.emit(current_path_);
    // The tag may already have a chip (present elsewhere in the directory but
    // not on this image); in that case just check it instead of adding a
    // duplicate. Block the handler so set_active() doesn't re-enter the write.
    auto it = chips_.find(Glib::ustring(tag));
    if (it != chips_.end()) {
        it->second.assign_conn.block(true);
        it->second.assign->set_active(true);
        it->second.assign_conn.block(false);
        return;
    }
    add_chip(tag, true, filter_tags_.count(tag) > 0);
}

}  // namespace pixview
