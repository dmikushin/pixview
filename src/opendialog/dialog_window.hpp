#pragma once
#include <gtkmm.h>
#include <gdkmm/pixbuf.h>
#include <filesystem>
#include <vector>
#include <thread>
#include <atomic>
#include <memory>

struct FileEntry {
    std::string name;
    std::string full_path;
    bool is_dir = false;
    uintmax_t size = 0;
};

class DialogWindow : public Gtk::Window {
public:
    explicit DialogWindow(const std::string& start_dir);
    ~DialogWindow() override;

    using FileSignal = sigc::signal<void(const std::string&)>;
    FileSignal signal_file_selected() { return file_selected_; }

private:
    void navigate_to(const std::string& dir);
    void build_breadcrumb();
    void populate_list();
    void on_row_activated(Gtk::ListBoxRow* row);
    void on_row_selected(Gtk::ListBoxRow* row);
    bool on_key_pressed(guint keyval, guint keycode, Gdk::ModifierType state);
    void go_up();
    void open_selected();
    void paste_clipboard();
    void on_clipboard_ready(Glib::RefPtr<Gio::AsyncResult>& result);
    void update_preview(int idx);
    void load_thumbnails();

    static bool is_image(const std::string& name);
    static std::string format_size(uintmax_t bytes);
    static int load_font_size();

    std::filesystem::path current_dir_;
    std::vector<FileEntry> entries_;
    bool show_hidden_ = false;

    // Layout: preview as full-window background, list overlaid
    Gtk::Overlay overlay_;
    Gtk::Picture preview_picture_;
    Gtk::Box main_box_{Gtk::Orientation::VERTICAL};
    Gtk::Box breadcrumb_box_{Gtk::Orientation::HORIZONTAL, 2};
    Gtk::ScrolledWindow scroll_;
    Gtk::ListBox list_box_;
    Gtk::Label preview_info_;

    // Bottom bar
    Gtk::Box button_box_{Gtk::Orientation::HORIZONTAL, 4};
    Gtk::Button paste_btn_{"Paste"};
    Gtk::Button cancel_btn_{"Cancel"};
    Gtk::Button open_btn_{"Open"};

    // Thumbnail background loading
    std::thread thumb_worker_;
    std::atomic<bool> thumb_cancel_{false};
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
    unsigned generation_ = 0;
    std::vector<Gtk::Image*> row_icons_;

    // Preview delay
    sigc::connection preview_timeout_;

    FileSignal file_selected_;
};
