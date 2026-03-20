#pragma once
#include <gtkmm.h>
#include <gdkmm/pixbuf.h>
#include <filesystem>
#include <vector>
#include <thread>
#include <atomic>
#include <memory>
#include <set>

enum class SortMode { NameAsc, NameDesc, MtimeAsc, MtimeDesc };

struct FileEntry {
    std::string name;
    std::string full_path;
    bool is_dir = false;
    uintmax_t size = 0;
    std::time_t mtime = 0;
};

class DialogWindow : public Gtk::Window {
public:
    DialogWindow(const std::string& start_dir,
                 bool save_mode, bool directory_mode, bool multiple_mode,
                 const std::string& initial_filename);
    ~DialogWindow() override;

    using FileSignal = sigc::signal<void(const std::string&)>;
    FileSignal signal_file_selected() { return file_selected_; }

private:
    void navigate_to(const std::string& dir);
    void sort_entries();
    void build_breadcrumb();
    void populate_list();
    void on_row_activated(Gtk::ListBoxRow* row);
    void on_row_selected(Gtk::ListBoxRow* row);
    bool on_key_pressed(guint keyval, guint keycode, Gdk::ModifierType state);
    void go_up();
    void confirm_selection();
    void toggle_mark(int idx);
    void update_open_btn();
    void paste_clipboard();
    void on_clipboard_ready(Glib::RefPtr<Gio::AsyncResult>& result);
    void update_preview(int idx);
    void load_thumbnails();
    void cycle_sort(bool by_date);
    void update_sort_label();

    static bool is_image(const std::string& name);
    static std::string format_size(uintmax_t bytes);
    static std::string format_mtime(std::time_t t);
    static std::string config_path();
    void load_config();
    void save_config();

    // Mode flags
    bool save_mode_ = false;
    bool directory_mode_ = false;
    bool multiple_mode_ = false;

    // Multiple mode state
    std::set<std::string> marked_paths_;

    std::filesystem::path current_dir_;
    std::vector<FileEntry> entries_;
    bool show_hidden_ = false;
    SortMode sort_mode_ = SortMode::NameAsc;
    int font_size_ = 11;
    bool fullscreen_mode_ = false;

    // Layout: preview as full-window background, list overlaid
    Gtk::Overlay overlay_;
    Gtk::Picture preview_picture_;
    Gtk::Box main_box_{Gtk::Orientation::VERTICAL};
    Gtk::Box breadcrumb_box_{Gtk::Orientation::HORIZONTAL, 2};
    Gtk::Button sort_btn_;
    Gtk::ScrolledWindow scroll_;
    Gtk::ListBox list_box_;
    Gtk::Label preview_info_;

    // Save mode bar
    Gtk::Box save_bar_{Gtk::Orientation::HORIZONTAL, 8};
    Gtk::Entry filename_entry_;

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
