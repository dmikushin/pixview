#include "dialog_window.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <set>

static const std::set<std::string> IMAGE_EXTENSIONS = {
    ".png", ".jpg", ".jpeg", ".gif", ".webp", ".tiff", ".tif",
    ".bmp", ".svg", ".heif", ".heic", ".jxl", ".ico", ".avif"
};

bool DialogWindow::is_image(const std::string& name) {
    auto ext = std::filesystem::path(name).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return IMAGE_EXTENSIONS.count(ext) > 0;
}

std::string DialogWindow::format_size(uintmax_t bytes) {
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " K";
    if (bytes < 1024ULL * 1024 * 1024) return std::to_string(bytes / (1024 * 1024)) + " M";
    return std::to_string(bytes / (1024ULL * 1024 * 1024)) + " G";
}

std::string DialogWindow::format_mtime(std::time_t t) {
    if (t == 0) return "";
    auto* tm = std::localtime(&t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%b %d %H:%M", tm);
    return buf;
}

std::string DialogWindow::config_path() {
    std::string dir;
    if (auto* xdg = std::getenv("XDG_CONFIG_HOME"))
        dir = xdg;
    else if (auto* home = std::getenv("HOME"))
        dir = std::string(home) + "/.config";
    else
        return {};
    return dir + "/pixdialog/config";
}

void DialogWindow::load_config() {
    auto path = config_path();
    if (path.empty()) return;

    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        auto pos = line.find('=');
        if (pos == std::string::npos) continue;
        auto key = line.substr(0, pos);
        auto val = line.substr(pos + 1);
        key.erase(key.find_last_not_of(" \t") + 1);
        key.erase(0, key.find_first_not_of(" \t"));
        val.erase(val.find_last_not_of(" \t") + 1);
        val.erase(0, val.find_first_not_of(" \t"));

        if (key == "font_size") {
            int sz = std::atoi(val.c_str());
            if (sz > 0) font_size_ = sz;
        } else if (key == "sort_mode") {
            if (val == "name_asc")  sort_mode_ = SortMode::NameAsc;
            if (val == "name_desc") sort_mode_ = SortMode::NameDesc;
            if (val == "mtime_asc") sort_mode_ = SortMode::MtimeAsc;
            if (val == "mtime_desc") sort_mode_ = SortMode::MtimeDesc;
        } else if (key == "window_mode") {
            fullscreen_mode_ = (val == "fullscreen");
        } else if (key == "last_dir") {
            if (!val.empty() && std::filesystem::is_directory(val))
                current_dir_ = val;
        }
    }
}

void DialogWindow::save_config() {
    auto path = config_path();
    if (path.empty()) return;

    auto dir = std::filesystem::path(path).parent_path();
    std::filesystem::create_directories(dir);

    std::string sm;
    switch (sort_mode_) {
        case SortMode::NameAsc:  sm = "name_asc"; break;
        case SortMode::NameDesc: sm = "name_desc"; break;
        case SortMode::MtimeAsc: sm = "mtime_asc"; break;
        case SortMode::MtimeDesc: sm = "mtime_desc"; break;
    }

    std::ofstream f(path);
    f << "font_size=" << font_size_ << "\n";
    f << "sort_mode=" << sm << "\n";
    f << "window_mode=" << (fullscreen_mode_ ? "fullscreen" : "floating") << "\n";
    f << "last_dir=" << current_dir_.string() << "\n";
}

DialogWindow::DialogWindow(const std::string& start_dir,
                           bool save_mode, bool directory_mode, bool multiple_mode,
                           const std::string& initial_filename)
    : save_mode_(save_mode), directory_mode_(directory_mode), multiple_mode_(multiple_mode)
{
    load_config();

    // 75% of screen
    auto display = Gdk::Display::get_default();
    auto monitor = display->get_monitors()->get_typed_object<Gdk::Monitor>(0);
    if (monitor) {
        Gdk::Rectangle geom;
        monitor->get_geometry(geom);
        set_default_size(geom.get_width() * 3 / 4, geom.get_height() * 3 / 4);
    } else {
        set_default_size(1200, 800);
    }
    if (fullscreen_mode_) fullscreen();

    if (save_mode_) set_title("Save File");
    else if (directory_mode_) set_title("Select Directory");
    else if (multiple_mode_) set_title("Select Files");
    else set_title("Open File");

    auto sz = std::to_string(font_size_) + "pt";
    auto sz_small = std::to_string(std::max(font_size_ - 1, 8)) + "pt";
    int row_h = font_size_ * 2 + 6;

    auto css = Gtk::CssProvider::create();
    css->load_from_string(
        "window { background-color: #0a0a1a; }\n"
        "picture { background-color: #0a0a1a; }\n"

        ".breadcrumb { background-color: rgba(22, 22, 30, 0.82); padding: 4px 8px; }\n"
        ".breadcrumb button {"
        "  background: rgba(36, 40, 59, 0.85); color: #7aa2f7; border: none;"
        "  border-radius: 3px; padding: 2px 10px; margin: 0 1px;"
        "  font-family: monospace; font-size: " + sz + "; min-height: 24px;"
        "}\n"
        ".breadcrumb button:hover { background: rgba(59, 66, 97, 0.9); }\n"
        ".breadcrumb-sep { color: #565f89; font-size: " + sz + "; padding: 0 2px; }\n"
        ".sort-btn { font-family: monospace; font-size: " + sz_small + "; color: #7dcfff;"
        "  background: rgba(36, 40, 59, 0.85); border: none; border-radius: 3px;"
        "  padding: 2px 10px; margin: 0 1px; }\n"
        ".sort-btn:hover { background: rgba(59, 66, 97, 0.9); color: #c0caf5; }\n"

        ".mc-list { background-color: rgba(26, 27, 38, 0.75); }\n"
        ".mc-list row { padding: 1px 6px; min-height: " + std::to_string(row_h) + "px;"
        "  background-color: transparent; }\n"
        ".mc-list row:selected { background-color: rgba(40, 52, 87, 0.85); }\n"
        ".mc-list row:focus { outline: none; }\n"

        ".mc-name  { font-family: monospace; font-size: " + sz + "; color: #a9b1d6; }\n"
        ".mc-dir   { font-family: monospace; font-size: " + sz + "; color: #e0af68; font-weight: bold; }\n"
        ".mc-img   { font-family: monospace; font-size: " + sz + "; color: #9ece6a; }\n"
        ".mc-mtime { font-family: monospace; font-size: " + sz + "; color: #565f89; }\n"
        ".mc-updir { font-family: monospace; font-size: " + sz + "; color: #bb9af7; font-weight: bold; }\n"
        ".mc-mark  { font-family: monospace; font-size: " + sz + "; color: #7aa2f7; }\n"

        ".preview-info { font-family: monospace; font-size: " + sz_small + "; color: #c0caf5;"
        "  background-color: rgba(22, 22, 30, 0.7); padding: 2px 8px; border-radius: 3px; }\n"

        ".save-bar { background-color: rgba(22, 22, 30, 0.82); padding: 6px 8px; }\n"
        ".save-bar label { font-family: monospace; font-size: " + sz + "; color: #7aa2f7; }\n"
        ".save-bar entry { background: rgba(36, 40, 59, 0.85); color: #c0caf5;"
        "  border: 1px solid rgba(122, 162, 247, 0.5); font-family: monospace;"
        "  font-size: " + sz + "; padding: 4px 8px; border-radius: 3px;"
        "  caret-color: #c0caf5; }\n"

        ".bottom-bar { background-color: rgba(22, 22, 30, 0.82); padding: 6px 8px; }\n"
        ".bottom-bar button {"
        "  background: rgba(36, 40, 59, 0.85); color: #a9b1d6; border: none;"
        "  padding: 6px 16px; font-family: monospace; font-size: " + sz + ";"
        "  border-radius: 3px;"
        "}\n"
        ".bottom-bar button:hover { background: rgba(59, 66, 97, 0.9); color: #c0caf5; }\n"
    );
    Gtk::StyleContext::add_provider_for_display(
        Gdk::Display::get_default(), css,
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // Background: full-window preview image
    preview_picture_.set_content_fit(Gtk::ContentFit::CONTAIN);
    preview_picture_.set_hexpand(true);
    preview_picture_.set_vexpand(true);

    // Breadcrumb bar + sort indicator
    breadcrumb_box_.add_css_class("breadcrumb");
    sort_btn_.add_css_class("sort-btn");
    sort_btn_.set_halign(Gtk::Align::END);
    sort_btn_.set_hexpand(true);
    sort_btn_.signal_clicked().connect([this]() {
        switch (sort_mode_) {
            case SortMode::NameAsc:   sort_mode_ = SortMode::NameDesc; break;
            case SortMode::NameDesc:  sort_mode_ = SortMode::MtimeDesc; break;
            case SortMode::MtimeDesc: sort_mode_ = SortMode::MtimeAsc; break;
            case SortMode::MtimeAsc:  sort_mode_ = SortMode::NameAsc; break;
        }
        thumb_cancel_ = true;
        if (thumb_worker_.joinable()) thumb_worker_.join();
        thumb_cancel_ = false;
        sort_entries();
        save_config();
        update_sort_label();
        populate_list();
        load_thumbnails();
    });
    main_box_.append(breadcrumb_box_);

    // File list (semi-transparent overlay)
    scroll_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
    list_box_.add_css_class("mc-list");
    list_box_.set_selection_mode(Gtk::SelectionMode::BROWSE);
    list_box_.set_activate_on_single_click(false);
    scroll_.set_child(list_box_);
    scroll_.set_hexpand(true);
    scroll_.set_vexpand(true);
    main_box_.append(scroll_);

    // Save mode: filename entry bar
    if (save_mode_) {
        save_bar_.add_css_class("save-bar");
        auto* label = Gtk::make_managed<Gtk::Label>("Filename:");
        save_bar_.append(*label);
        filename_entry_.set_hexpand(true);
        filename_entry_.set_text(initial_filename);
        filename_entry_.signal_activate().connect(
            sigc::mem_fun(*this, &DialogWindow::confirm_selection));
        save_bar_.append(filename_entry_);
        main_box_.append(save_bar_);
    }

    // Bottom bar
    button_box_.add_css_class("bottom-bar");
    preview_info_.add_css_class("preview-info");
    preview_info_.set_hexpand(true);
    preview_info_.set_xalign(0);
    preview_info_.set_ellipsize(Pango::EllipsizeMode::END);
    button_box_.append(paste_btn_);
    button_box_.append(preview_info_);
    button_box_.append(cancel_btn_);

    if (save_mode_) open_btn_.set_label("Save");
    else if (directory_mode_) open_btn_.set_label("Select");
    else if (multiple_mode_) open_btn_.set_label("Select (0)");
    button_box_.append(open_btn_);
    main_box_.append(button_box_);

    // Overlay: picture base + semi-transparent UI on top
    main_box_.set_hexpand(true);
    main_box_.set_vexpand(true);
    overlay_.set_child(preview_picture_);
    overlay_.add_overlay(main_box_);
    set_child(overlay_);

    // Signals
    list_box_.signal_row_activated().connect(
        sigc::mem_fun(*this, &DialogWindow::on_row_activated));
    list_box_.signal_row_selected().connect(
        sigc::mem_fun(*this, &DialogWindow::on_row_selected));
    cancel_btn_.signal_clicked().connect([this]() { close(); });
    open_btn_.signal_clicked().connect(
        sigc::mem_fun(*this, &DialogWindow::confirm_selection));
    paste_btn_.signal_clicked().connect(
        sigc::mem_fun(*this, &DialogWindow::paste_clipboard));

    // Key controller
    auto key_ctrl = Gtk::EventControllerKey::create();
    key_ctrl->signal_key_pressed().connect(
        sigc::mem_fun(*this, &DialogWindow::on_key_pressed), false);
    add_controller(key_ctrl);

    // Use last_dir from config if start_dir is default
    std::string effective_dir = start_dir;
    if (start_dir == "." && !current_dir_.empty())
        effective_dir = current_dir_.string();

    navigate_to(effective_dir);
}

DialogWindow::~DialogWindow() {
    *alive_ = false;
    thumb_cancel_ = true;
    if (thumb_worker_.joinable()) thumb_worker_.join();
}

void DialogWindow::navigate_to(const std::string& dir) {
    namespace fs = std::filesystem;

    thumb_cancel_ = true;
    if (thumb_worker_.joinable()) thumb_worker_.join();
    thumb_cancel_ = false;

    try {
        current_dir_ = fs::canonical(dir);
    } catch (...) {
        return;
    }

    entries_.clear();

    // Parent directory
    if (current_dir_ != current_dir_.root_path()) {
        entries_.push_back({"..", current_dir_.parent_path().string(), true, 0, 0});
    }

    std::vector<FileEntry> dirs, files;
    try {
        for (auto& e : fs::directory_iterator(current_dir_)) {
            auto name = e.path().filename().string();
            if (!show_hidden_ && !name.empty() && name[0] == '.') continue;

            FileEntry fe;
            fe.name = name;
            fe.full_path = e.path().string();
            try { fe.is_dir = e.is_directory(); } catch (...) { continue; }
            if (!fe.is_dir) {
                try { fe.size = e.file_size(); } catch (...) {}
            }
            try {
                auto ftime = e.last_write_time();
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - decltype(ftime)::clock::now() + std::chrono::system_clock::now());
                fe.mtime = std::chrono::system_clock::to_time_t(sctp);
            } catch (...) {}
            (fe.is_dir ? dirs : files).push_back(std::move(fe));
        }
    } catch (...) {}

    entries_.insert(entries_.end(), dirs.begin(), dirs.end());
    entries_.insert(entries_.end(), files.begin(), files.end());
    sort_entries();

    save_config();
    set_title(current_dir_.string());
    build_breadcrumb();
    populate_list();
    load_thumbnails();
}

void DialogWindow::sort_entries() {
    auto begin = entries_.begin();
    if (!entries_.empty() && entries_[0].name == "..") ++begin;

    auto dir_end = std::stable_partition(begin, entries_.end(),
        [](const FileEntry& e) { return e.is_dir; });

    auto cmp = [this](const FileEntry& a, const FileEntry& b) {
        switch (sort_mode_) {
            case SortMode::NameAsc:   return a.name < b.name;
            case SortMode::NameDesc:  return a.name > b.name;
            case SortMode::MtimeAsc:  return a.mtime < b.mtime;
            case SortMode::MtimeDesc: return a.mtime > b.mtime;
        }
        return false;
    };

    std::sort(begin, dir_end, cmp);
    std::sort(dir_end, entries_.end(), cmp);
}

void DialogWindow::build_breadcrumb() {
    while (auto* child = breadcrumb_box_.get_first_child())
        breadcrumb_box_.remove(*child);

    std::filesystem::path p = current_dir_;
    std::vector<std::pair<std::string, std::string>> segments;

    while (true) {
        auto name = p.filename().string();
        if (name.empty()) name = "/";
        segments.emplace_back(name, p.string());
        if (!p.has_parent_path() || p == p.parent_path()) break;
        p = p.parent_path();
    }
    std::reverse(segments.begin(), segments.end());

    for (size_t i = 0; i < segments.size(); ++i) {
        if (i > 0) {
            auto* sep = Gtk::make_managed<Gtk::Label>("›");
            sep->add_css_class("breadcrumb-sep");
            breadcrumb_box_.append(*sep);
        }
        auto* btn = Gtk::make_managed<Gtk::Button>(segments[i].first);
        auto path = segments[i].second;
        btn->signal_clicked().connect([this, path]() { navigate_to(path); });
        breadcrumb_box_.append(*btn);
    }

    update_sort_label();
    breadcrumb_box_.append(sort_btn_);
}

void DialogWindow::update_sort_label() {
    switch (sort_mode_) {
        case SortMode::NameAsc:   sort_btn_.set_label("name ↑"); break;
        case SortMode::NameDesc:  sort_btn_.set_label("name ↓"); break;
        case SortMode::MtimeAsc:  sort_btn_.set_label("date ↑"); break;
        case SortMode::MtimeDesc: sort_btn_.set_label("date ↓"); break;
    }
}

void DialogWindow::populate_list() {
    while (auto* child = list_box_.get_first_child())
        list_box_.remove(*child);
    row_icons_.clear();

    for (size_t i = 0; i < entries_.size(); ++i) {
        auto& e = entries_[i];
        auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);

        // Multi-select mark
        if (multiple_mode_ && !e.is_dir) {
            bool marked = marked_paths_.count(e.full_path) > 0;
            auto* mark = Gtk::make_managed<Gtk::Label>(marked ? "[+]" : "[ ]");
            mark->add_css_class("mc-mark");
            row->append(*mark);
        }

        // Icon / thumbnail placeholder
        auto* icon = Gtk::make_managed<Gtk::Image>();
        icon->set_pixel_size(24);
        icon->set_from_icon_name(e.is_dir ? "folder" : "text-x-generic");
        row->append(*icon);
        row_icons_.push_back(icon);

        // Name
        auto* name_lbl = Gtk::make_managed<Gtk::Label>(
            e.is_dir && e.name != ".." ? e.name + "/" : e.name);
        name_lbl->set_xalign(0);
        name_lbl->set_hexpand(true);
        name_lbl->set_ellipsize(Pango::EllipsizeMode::END);
        if (e.name == "..") name_lbl->add_css_class("mc-updir");
        else if (e.is_dir) name_lbl->add_css_class("mc-dir");
        else if (is_image(e.name)) name_lbl->add_css_class("mc-img");
        else name_lbl->add_css_class("mc-name");
        row->append(*name_lbl);

        // Modification time
        std::string time_text;
        if (e.name == "..") time_text = "UP-DIR";
        else if (e.mtime > 0) time_text = format_mtime(e.mtime);

        auto* mtime_lbl = Gtk::make_managed<Gtk::Label>(time_text);
        mtime_lbl->set_xalign(1);
        mtime_lbl->add_css_class("mc-mtime");
        mtime_lbl->set_size_request(120, -1);
        row->append(*mtime_lbl);

        list_box_.append(*row);
    }

    // Focus first row
    if (auto* first = list_box_.get_row_at_index(0)) {
        list_box_.select_row(*first);
        first->grab_focus();
    }
}

void DialogWindow::on_row_activated(Gtk::ListBoxRow* row) {
    if (!row) return;
    int idx = row->get_index();
    if (idx < 0 || idx >= static_cast<int>(entries_.size())) return;

    auto& e = entries_[idx];

    // Directories always navigate (in all modes)
    if (e.is_dir) {
        navigate_to(e.full_path);
        return;
    }

    // Save mode: populate filename entry
    if (save_mode_) {
        filename_entry_.set_text(e.name);
        filename_entry_.grab_focus();
        return;
    }

    // Multiple mode: toggle mark
    if (multiple_mode_) {
        toggle_mark(idx);
        return;
    }

    // Default single-file open
    file_selected_.emit(e.full_path);
    close();
}

void DialogWindow::on_row_selected(Gtk::ListBoxRow* row) {
    preview_timeout_.disconnect();
    if (!row) return;
    int idx = row->get_index();
    if (idx < 0 || idx >= static_cast<int>(entries_.size())) return;

    auto& e = entries_[idx];

    // In save mode, fill entry with selected filename
    if (save_mode_ && !e.is_dir && e.name != "..") {
        filename_entry_.set_text(e.name);
    }

    if (!e.is_dir && is_image(e.name)) {
        int capture_idx = idx;
        preview_timeout_ = Glib::signal_timeout().connect([this, capture_idx]() {
            update_preview(capture_idx);
            return false;
        }, 80);
    } else {
        preview_picture_.set_paintable(Glib::RefPtr<Gdk::Paintable>());
        preview_info_.set_text(e.is_dir ? "" : e.name);
    }
}

void DialogWindow::update_preview(int idx) {
    if (idx < 0 || idx >= static_cast<int>(entries_.size())) return;
    auto& e = entries_[idx];

    try {
        preview_picture_.set_filename(e.full_path);

        int w = 0, h = 0;
        gdk_pixbuf_get_file_info(e.full_path.c_str(), &w, &h);

        std::string info = e.name + "  " + format_size(e.size);
        if (w > 0 && h > 0)
            info += "  " + std::to_string(w) + "x" + std::to_string(h);
        preview_info_.set_text(info);
    } catch (...) {
        preview_picture_.set_paintable(Glib::RefPtr<Gdk::Paintable>());
        preview_info_.set_text(e.name);
    }
}

void DialogWindow::toggle_mark(int idx) {
    if (idx < 0 || idx >= static_cast<int>(entries_.size())) return;
    auto& e = entries_[idx];
    if (e.is_dir) return;

    if (marked_paths_.count(e.full_path))
        marked_paths_.erase(e.full_path);
    else
        marked_paths_.insert(e.full_path);

    thumb_cancel_ = true;
    if (thumb_worker_.joinable()) thumb_worker_.join();
    thumb_cancel_ = false;

    update_open_btn();
    populate_list();
    load_thumbnails();

    // Re-select the row we were on
    if (auto* row = list_box_.get_row_at_index(idx)) {
        list_box_.select_row(*row);
        row->grab_focus();
    }
}

void DialogWindow::update_open_btn() {
    if (multiple_mode_) {
        open_btn_.set_label("Select (" + std::to_string(marked_paths_.size()) + ")");
    }
}

void DialogWindow::confirm_selection() {
    if (save_mode_) {
        auto filename = std::string(filename_entry_.get_text());
        if (!filename.empty()) {
            auto path = (current_dir_ / filename).string();
            file_selected_.emit(path);
            close();
        }
        return;
    }

    if (directory_mode_) {
        file_selected_.emit(current_dir_.string());
        close();
        return;
    }

    if (multiple_mode_) {
        if (marked_paths_.empty()) return;
        std::string result;
        for (auto& p : marked_paths_) {
            if (!result.empty()) result += '\n';
            result += p;
        }
        file_selected_.emit(result);
        close();
        return;
    }

    // Default: single file — activate selected row
    if (auto* row = list_box_.get_selected_row())
        on_row_activated(row);
}

void DialogWindow::cycle_sort(bool by_date) {
    if (by_date) {
        sort_mode_ = (sort_mode_ == SortMode::MtimeDesc)
            ? SortMode::MtimeAsc : SortMode::MtimeDesc;
    } else {
        sort_mode_ = (sort_mode_ == SortMode::NameAsc)
            ? SortMode::NameDesc : SortMode::NameAsc;
    }

    thumb_cancel_ = true;
    if (thumb_worker_.joinable()) thumb_worker_.join();
    thumb_cancel_ = false;

    sort_entries();
    save_config();
    update_sort_label();
    populate_list();
    load_thumbnails();
}

bool DialogWindow::on_key_pressed(guint keyval, guint keycode, Gdk::ModifierType state) {
    bool ctrl = (state & Gdk::ModifierType::CONTROL_MASK) != Gdk::ModifierType{};

    if (ctrl) {
        auto key = gdk_keyval_to_lower(keyval);
        if (key == GDK_KEY_v) { paste_clipboard(); return true; }
        if (key == GDK_KEY_h) {
            show_hidden_ = !show_hidden_;
            navigate_to(current_dir_.string());
            return true;
        }
    }

    // Don't intercept letter keys when filename entry has focus
    if (save_mode_ && filename_entry_.has_focus())
        return false;

    // Space in multiple mode: toggle mark
    if (multiple_mode_ && keycode == 65) { // Space
        if (auto* row = list_box_.get_selected_row()) {
            int idx = row->get_index();
            if (idx >= 0 && idx < static_cast<int>(entries_.size()) && !entries_[idx].is_dir) {
                toggle_mark(idx);
                return true;
            }
        }
    }

    // Letter keys for sort
    auto key = gdk_keyval_to_lower(keyval);
    if (key == GDK_KEY_n) { cycle_sort(false); return true; }
    if (key == GDK_KEY_d) { cycle_sort(true); return true; }

    switch (keycode) {
        case 9: // Escape
            close();
            return true;
        case 22: // Backspace
            go_up();
            return true;
        default:
            return false;
    }
}

void DialogWindow::go_up() {
    if (current_dir_ != current_dir_.root_path())
        navigate_to(current_dir_.parent_path().string());
}

void DialogWindow::paste_clipboard() {
    get_clipboard()->read_texture_async(
        [this](Glib::RefPtr<Gio::AsyncResult>& result) {
            on_clipboard_ready(result);
        });
}

void DialogWindow::on_clipboard_ready(Glib::RefPtr<Gio::AsyncResult>& result) {
    try {
        auto texture = get_clipboard()->read_texture_finish(result);
        if (!texture) return;

        auto path = std::filesystem::temp_directory_path() /
                    ("pixdialog_" + std::to_string(std::time(nullptr)) + ".png");
        gdk_texture_save_to_png(texture->gobj(), path.c_str());

        file_selected_.emit(path.string());
        close();
    } catch (...) {}
}

void DialogWindow::load_thumbnails() {
    ++generation_;
    auto gen = generation_;
    auto alive = alive_;

    std::vector<std::pair<int, std::string>> images;
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].is_dir && is_image(entries_[i].name))
            images.emplace_back(static_cast<int>(i), entries_[i].full_path);
    }

    if (images.empty()) return;

    thumb_worker_ = std::thread([this, images = std::move(images), gen, alive]() {
        for (size_t i = 0; i < images.size(); ++i) {
            if (thumb_cancel_) break;
            int idx = images[i].first;
            const auto& path = images[i].second;

            auto ext = std::filesystem::path(path).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".svg") continue;

            try {
                auto pb = Gdk::Pixbuf::create_from_file(path, 24, 24, true);
                Glib::signal_idle().connect_once([this, idx, pb, alive, gen]() {
                    if (*alive && gen == generation_ &&
                        idx < static_cast<int>(row_icons_.size()))
                        row_icons_[idx]->set(pb);
                });
            } catch (...) {}
        }
    });
}
