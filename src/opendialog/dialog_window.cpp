#include "dialog_window.hpp"
#include <algorithm>
#include <ctime>
#include <cstdlib>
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

int DialogWindow::load_font_size() {
    // $XDG_CONFIG_HOME/pixdialog/config, fallback ~/.config/pixdialog/config
    std::string config_dir;
    if (auto* xdg = std::getenv("XDG_CONFIG_HOME"))
        config_dir = xdg;
    else if (auto* home = std::getenv("HOME"))
        config_dir = std::string(home) + "/.config";
    else
        return 11;

    std::ifstream f(config_dir + "/pixdialog/config");
    std::string line;
    while (std::getline(f, line)) {
        // strip whitespace
        auto pos = line.find('=');
        if (pos == std::string::npos) continue;
        auto key = line.substr(0, pos);
        auto val = line.substr(pos + 1);
        // trim
        key.erase(key.find_last_not_of(" \t") + 1);
        key.erase(0, key.find_first_not_of(" \t"));
        val.erase(val.find_last_not_of(" \t") + 1);
        val.erase(0, val.find_first_not_of(" \t"));
        if (key == "font_size") {
            int sz = std::atoi(val.c_str());
            if (sz > 0) return sz;
        }
    }
    return 11; // default: same as i3blocks
}

DialogWindow::DialogWindow(const std::string& start_dir) {
    set_default_size(900, 600);
    set_title("Open File");

    int fs = load_font_size();
    auto sz = std::to_string(fs) + "pt";
    auto sz_small = std::to_string(std::max(fs - 1, 8)) + "pt";
    int row_h = fs * 2 + 6;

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

        ".mc-list { background-color: rgba(26, 27, 38, 0.75); }\n"
        ".mc-list row { padding: 1px 6px; min-height: " + std::to_string(row_h) + "px;"
        "  background-color: transparent; }\n"
        ".mc-list row:selected { background-color: rgba(40, 52, 87, 0.85); }\n"
        ".mc-list row:focus { outline: none; }\n"

        ".mc-name  { font-family: monospace; font-size: " + sz + "; color: #a9b1d6; }\n"
        ".mc-dir   { font-family: monospace; font-size: " + sz + "; color: #e0af68; font-weight: bold; }\n"
        ".mc-img   { font-family: monospace; font-size: " + sz + "; color: #9ece6a; }\n"
        ".mc-size  { font-family: monospace; font-size: " + sz + "; color: #565f89; }\n"
        ".mc-updir { font-family: monospace; font-size: " + sz + "; color: #bb9af7; font-weight: bold; }\n"

        ".preview-info { font-family: monospace; font-size: " + sz_small + "; color: #c0caf5;"
        "  background-color: rgba(22, 22, 30, 0.7); padding: 2px 8px; border-radius: 3px; }\n"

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

    // Breadcrumb bar
    breadcrumb_box_.add_css_class("breadcrumb");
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

    // Bottom bar: [Paste] [info...] [Cancel] [Open]
    button_box_.add_css_class("bottom-bar");
    preview_info_.add_css_class("preview-info");
    preview_info_.set_hexpand(true);
    preview_info_.set_xalign(0);
    preview_info_.set_ellipsize(Pango::EllipsizeMode::END);
    button_box_.append(paste_btn_);
    button_box_.append(preview_info_);
    button_box_.append(cancel_btn_);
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
        sigc::mem_fun(*this, &DialogWindow::open_selected));
    paste_btn_.signal_clicked().connect(
        sigc::mem_fun(*this, &DialogWindow::paste_clipboard));

    // Key controller
    auto key_ctrl = Gtk::EventControllerKey::create();
    key_ctrl->signal_key_pressed().connect(
        sigc::mem_fun(*this, &DialogWindow::on_key_pressed), false);
    add_controller(key_ctrl);

    navigate_to(start_dir);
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
        entries_.push_back({"..", current_dir_.parent_path().string(), true, 0});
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
            (fe.is_dir ? dirs : files).push_back(std::move(fe));
        }
    } catch (...) {}

    auto cmp = [](const FileEntry& a, const FileEntry& b) { return a.name < b.name; };
    std::sort(dirs.begin(), dirs.end(), cmp);
    std::sort(files.begin(), files.end(), cmp);

    entries_.insert(entries_.end(), dirs.begin(), dirs.end());
    entries_.insert(entries_.end(), files.begin(), files.end());

    set_title(current_dir_.string());
    build_breadcrumb();
    populate_list();
    load_thumbnails();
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
}

void DialogWindow::populate_list() {
    while (auto* child = list_box_.get_first_child())
        list_box_.remove(*child);
    row_icons_.clear();

    for (size_t i = 0; i < entries_.size(); ++i) {
        auto& e = entries_[i];
        auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);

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

        // Size / type
        std::string size_text;
        if (e.name == "..") size_text = "UP-DIR";
        else if (e.is_dir) size_text = "<DIR>";
        else size_text = format_size(e.size);

        auto* size_lbl = Gtk::make_managed<Gtk::Label>(size_text);
        size_lbl->set_xalign(1);
        size_lbl->add_css_class("mc-size");
        size_lbl->set_size_request(80, -1);
        row->append(*size_lbl);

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
    if (e.is_dir) {
        navigate_to(e.full_path);
    } else {
        file_selected_.emit(e.full_path);
        close();
    }
}

void DialogWindow::on_row_selected(Gtk::ListBoxRow* row) {
    preview_timeout_.disconnect();
    if (!row) return;
    int idx = row->get_index();
    if (idx < 0 || idx >= static_cast<int>(entries_.size())) return;

    auto& e = entries_[idx];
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

void DialogWindow::open_selected() {
    if (auto* row = list_box_.get_selected_row())
        on_row_activated(row);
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
