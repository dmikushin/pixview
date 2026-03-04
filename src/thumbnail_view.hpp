#pragma once
#include <gtkmm.h>
#include <gdkmm/pixbuf.h>
#include <string>
#include <vector>
#include <thread>
#include <memory>
#include <atomic>

class ThumbnailView : public Gtk::ScrolledWindow {
public:
    ThumbnailView();
    ~ThumbnailView() override;

    void load(const std::vector<std::string>& files, int current_index);
    void set_current(int index);

    using SelectSignal = sigc::signal<void(int)>;
    SelectSignal signal_selected() { return selected_; }

private:
    static constexpr int THUMB_SIZE = 160;

    void generate_thumbnails(std::vector<std::string> files, unsigned gen);
    void on_thumb_ready(int index, Glib::RefPtr<Gdk::Pixbuf> thumb);

    Gtk::FlowBox flow_box_;
    std::vector<Gtk::Image*> images_;
    std::vector<Glib::RefPtr<Gdk::Pixbuf>> thumbnails_;

    std::thread worker_;
    std::atomic<bool> cancel_{false};
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
    unsigned generation_ = 0;

    int current_index_ = -1;
    SelectSignal selected_;
};
