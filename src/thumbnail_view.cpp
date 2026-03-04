#include "thumbnail_view.hpp"
#include <algorithm>
#include <filesystem>

ThumbnailView::ThumbnailView() {
    set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    flow_box_.set_homogeneous(true);
    flow_box_.set_selection_mode(Gtk::SelectionMode::SINGLE);
    flow_box_.set_max_children_per_line(20);
    flow_box_.set_min_children_per_line(3);
    flow_box_.set_column_spacing(4);
    flow_box_.set_row_spacing(4);

    flow_box_.signal_child_activated().connect([this](Gtk::FlowBoxChild* child) {
        if (child) {
            int idx = child->get_index();
            current_index_ = idx;
            selected_.emit(idx);
        }
    });

    set_child(flow_box_);
}

ThumbnailView::~ThumbnailView() {
    *alive_ = false;
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

void ThumbnailView::load(const std::vector<std::string>& files, int current_index) {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
    cancel_ = false;

    // Clear old thumbnails
    while (auto* child = flow_box_.get_first_child()) {
        flow_box_.remove(*child);
    }
    images_.clear();
    thumbnails_.clear();
    thumbnails_.resize(files.size());

    // Create placeholder images
    for (size_t i = 0; i < files.size(); ++i) {
        auto* image = Gtk::make_managed<Gtk::Image>();
        image->set_pixel_size(THUMB_SIZE);
        image->set_from_icon_name("image-x-generic");
        images_.push_back(image);
        flow_box_.append(*image);
    }

    current_index_ = current_index;

    // Select current
    if (current_index >= 0 && current_index < static_cast<int>(files.size())) {
        auto* child = flow_box_.get_child_at_index(current_index);
        if (child) flow_box_.select_child(*child);
    }

    // Start background loading
    ++generation_;
    worker_ = std::thread(&ThumbnailView::generate_thumbnails, this, files, generation_);
}

void ThumbnailView::set_current(int index) {
    current_index_ = index;
    auto* child = flow_box_.get_child_at_index(index);
    if (child) {
        flow_box_.select_child(*child);
        // Scroll to make visible — use the child's allocation
    }
}

void ThumbnailView::generate_thumbnails(std::vector<std::string> files, unsigned gen) {
    auto alive = alive_;
    for (size_t i = 0; i < files.size() && !cancel_; ++i) {
        try {
            // Skip SVG — librsvg is not thread-safe
            auto ext = std::filesystem::path(files[i]).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".svg") continue;

            auto pb = Gdk::Pixbuf::create_from_file(files[i], THUMB_SIZE, THUMB_SIZE, true);
            int idx = static_cast<int>(i);
            Glib::signal_idle().connect_once([this, idx, pb, alive, gen]() {
                if (*alive && gen == generation_)
                    on_thumb_ready(idx, pb);
            });
        } catch (...) {
        }
    }
}

void ThumbnailView::on_thumb_ready(int index, Glib::RefPtr<Gdk::Pixbuf> thumb) {
    if (index < 0 || index >= static_cast<int>(images_.size())) return;
    thumbnails_[index] = thumb;
    images_[index]->set(thumb);
}
