#include "app_window.hpp"
#include <filesystem>
#include <iostream>

// Hardware keycodes for non-letter keys (layout-independent)
namespace keycode {
    constexpr guint Escape = 9;
    constexpr guint Return = 36;
    constexpr guint Space  = 65;
    constexpr guint F11    = 95;
    constexpr guint Home   = 110;
    constexpr guint Left   = 113;
    constexpr guint Right  = 114;
    constexpr guint End    = 115;
    constexpr guint Delete = 119;
}

AppWindow::AppWindow() {
    set_default_size(1200, 800);
    set_title("pixview");

    // Dark background via CSS
    auto css = Gtk::CssProvider::create();
    css->load_from_string("window { background-color: #1e1e1e; }");
    Gtk::StyleContext::add_provider_for_display(
        Gdk::Display::get_default(), css,
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // Stack: image view vs thumbnail view
    stack_.set_transition_type(Gtk::StackTransitionType::CROSSFADE);
    stack_.set_transition_duration(150);
    stack_.add(image_view_, "image");
    stack_.add(thumbnail_view_, "thumbnails");
    stack_.set_visible_child("image");

    image_view_.set_hexpand(true);
    image_view_.set_vexpand(true);
    thumbnail_view_.set_hexpand(true);
    thumbnail_view_.set_vexpand(true);

    // Overlay: stack as background, tags overlay on top (right-aligned).
    overlay_.set_child(stack_);
    overlay_.add_overlay(tags_overlay_);
    set_child(overlay_);

    setup_key_controller();

    // Thumbnail selection → open image
    thumbnail_view_.signal_selected().connect([this](int idx) {
        if (image_list_.go_to(idx)) {
            navigate(true);
            hide_thumbnails();
        }
    });

    // Crop applied → save
    image_view_.signal_crop_applied().connect(
        sigc::mem_fun(*this, &AppWindow::save_crop));

    tags_overlay_.signal_filter_changed().connect(
        sigc::mem_fun(*this, &AppWindow::on_filter_changed));

    // Keep the filter cache honest: tags the user just edited must be visible
    // to the very next arrow press.
    tags_overlay_.signal_tags_written().connect(
        [this](const std::string& path) {
            tag_cache_.update(path);
            on_filter_changed();
        });
}

AppWindow::~AppWindow() {
    title_restore_.disconnect();
}

void AppWindow::setup_key_controller() {
    auto key_ctrl = Gtk::EventControllerKey::create();
    // CAPTURE phase: the tags overlay puts focus in a Gtk::Entry, whose
    // internal GtkText binds Left/Right to its move-cursor action and consumes
    // them. In the default BUBBLE phase the window would never see the arrows,
    // so navigating to the next image while tagging would be impossible.
    // Capturing first lets on_key_pressed() claim the navigation keys and
    // return false for everything else, so typing in the entry still works.
    key_ctrl->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    key_ctrl->signal_key_pressed().connect(
        sigc::mem_fun(*this, &AppWindow::on_key_pressed), false);
    add_controller(key_ctrl);
}

bool AppWindow::on_key_pressed(guint keyval, guint keycode, Gdk::ModifierType state) {
    bool shift = (state & Gdk::ModifierType::SHIFT_MASK) != Gdk::ModifierType{};
    bool ctrl = (state & Gdk::ModifierType::CONTROL_MASK) != Gdk::ModifierType{};

    if (ctrl && gdk_keyval_to_lower(keyval) == GDK_KEY_c &&
        !tags_overlay_.active()) {
        copy_path_to_clipboard();
        return true;
    }

    if (image_view_.is_cropping()) {
        if (keycode == keycode::Return) {
            image_view_.apply_crop();
            return true;
        }
        if (keycode == keycode::Escape) {
            image_view_.cancel_crop();
            return true;
        }
        return false;
    }

    // If the tags overlay is open, focus lives in its text entry. This handler
    // runs in the CAPTURE phase, so it sees keys before the entry does — claim
    // only what the tagging workflow needs and let everything else fall through
    // to the entry. Home/End are deliberately NOT claimed: inside a text field
    // they must still jump to line start/end.
    if (tags_overlay_.active()) {
        if (keycode == keycode::Escape) {
            tags_overlay_.deactivate();
            return true;
        }
        if (shift && gdk_keyval_to_lower(keyval) == GDK_KEY_t) {
            tags_overlay_.deactivate();
            return true;
        }
        // Flip through images without leaving the tag panel. Only while the
        // new-tag field is empty — otherwise the arrows belong to the text
        // cursor so the user can edit what they are typing.
        if (tags_overlay_.entry_is_empty()) {
            switch (keycode) {
                case keycode::Left:
                    navigate_step(false);
                    return true;
                case keycode::Right:
                    navigate_step(true);
                    return true;
                default:
                    break;
            }
        }
        return false;
    }

    // Non-letter keys: use hardware keycodes (layout-independent)
    switch (keycode) {
        case keycode::Left:
            navigate_step(false);
            return true;
        case keycode::Right:
            navigate_step(true);
            return true;
        case keycode::Home:
            navigate(image_list_.go_first());
            return true;
        case keycode::End:
            navigate(image_list_.go_last());
            return true;
        case keycode::Escape:
            close();
            return true;
        case keycode::F11:
            if (fullscreen_) {
                unfullscreen();
                fullscreen_ = false;
            } else {
                fullscreen();
                fullscreen_ = true;
            }
            return true;
        case keycode::Space:
            image_view_.reset_zoom();
            return true;
        case keycode::Delete:
            delete_current();
            return true;
        default:
            break;
    }

    // Letter keys: use keyval (works with any layout, remapped keyboards)
    auto key = gdk_keyval_to_lower(keyval);
    switch (key) {
        case GDK_KEY_r:
            if (shift)
                image_view_.rotate_ccw();
            else
                image_view_.rotate_cw();
            return true;
        case GDK_KEY_f:
            if (shift)
                image_view_.flip_vertical();
            else
                image_view_.flip_horizontal();
            return true;
        case GDK_KEY_q:
            close();
            return true;
        case GDK_KEY_t:
            if (shift)
                toggle_tags_overlay();
            else if (thumbnails_visible_)
                hide_thumbnails();
            else
                show_thumbnails();
            return true;
        case GDK_KEY_c:
            image_view_.start_crop();
            return true;
        default:
            return false;
    }
}

void AppWindow::open_file(const std::string& path) {
    if (!image_list_.load(path)) {
        std::cerr << "pixview: no images found in directory of " << path << "\n";
        return;
    }
    // A different directory invalidates every cached path.
    tag_cache_.clear();
    image_view_.load_image(image_list_.current());
    update_title();
    watch_current_file();
}

void AppWindow::navigate(bool changed) {
    if (!changed || image_list_.empty()) return;
    image_view_.load_image(image_list_.current());
    update_title();
    watch_current_file();
    if (tags_overlay_.active()) {
        tags_overlay_.set_current_path(image_list_.current());
    }
}

void AppWindow::navigate_step(bool forward) {
    if (image_list_.empty()) return;

    if (!filter_active()) {
        navigate(forward ? image_list_.next() : image_list_.prev());
        return;
    }

    const auto& wanted = tags_overlay_.filter_tags();
    auto pred = [this, &wanted](const std::string& path) {
        return tag_cache_.matches_any(path, wanted);
    };

    bool moved = forward ? image_list_.next_matching(pred)
                         : image_list_.prev_matching(pred);
    if (moved) {
        navigate(true);
    } else {
        // Either nothing else matches, or the only match is where we already
        // are. Say so instead of leaving the arrow key looking broken.
        flash_title("No other image matches the filter");
    }
}

void AppWindow::on_filter_changed() {
    if (image_list_.empty()) return;

    const auto& wanted = tags_overlay_.filter_tags();
    if (wanted.empty()) {
        tags_overlay_.set_match_counts(0, image_list_.size());
        update_title();
        return;
    }

    // Build the cache the first time a filter is switched on; afterwards it is
    // patched incrementally as tags are written, so toggling further funnels
    // does not re-scan the directory.
    if (tag_cache_.empty()) {
        tag_cache_.rebuild(image_list_.directory());
    }

    auto pred = [this, &wanted](const std::string& path) {
        return tag_cache_.matches_any(path, wanted);
    };
    tags_overlay_.set_match_counts(image_list_.count_matching(pred),
                                   image_list_.size());
    update_title();
}

void AppWindow::flash_title(const std::string& message) {
    title_restore_.disconnect();
    set_title(message);
    title_restore_ = Glib::signal_timeout().connect_seconds([this]() {
        update_title();
        return false;
    }, 2);
}

void AppWindow::delete_current() {
    if (image_list_.empty()) return;

    auto path = image_list_.current();
    auto file = Gio::File::create_for_path(path);
    try {
        // Trash, not remove: one keypress must not destroy data irrecoverably.
        if (!file->trash()) {
            flash_title("Could not move to trash: " +
                        std::filesystem::path(path).filename().string());
            return;
        }
    } catch (const Glib::Error& e) {
        // Trash is unavailable on some mounts (no .Trash dir, foreign
        // filesystem). Say why rather than appearing to ignore the key.
        flash_title(std::string("Could not move to trash: ") + e.what());
        return;
    }

    // Stop watching a file that no longer exists, and forget its tags so a
    // filter cannot match a deleted path.
    file_monitor_.reset();
    tag_cache_.forget(path);

    if (!image_list_.remove_current()) {
        // That was the last image in the directory; nothing left to show.
        close();
        return;
    }

    // remove_current() lands on the next file in directory order, which need
    // not satisfy an active filter. Arrows honour the filter, so deletion must
    // too — otherwise Del would silently drop the user outside their selection.
    if (filter_active()) {
        const auto& wanted = tags_overlay_.filter_tags();
        auto pred = [this, &wanted](const std::string& p) {
            return tag_cache_.matches_any(p, wanted);
        };
        if (!pred(image_list_.current())) {
            // Fall through to the unfiltered file if the filter now matches
            // nothing: showing something real beats showing an empty window.
            image_list_.next_matching(pred);
        }
    }

    image_view_.load_image(image_list_.current());
    update_title();
    watch_current_file();
    if (tags_overlay_.active()) {
        tags_overlay_.set_current_path(image_list_.current());
    }
    if (filter_active()) on_filter_changed();
}

void AppWindow::toggle_tags_overlay() {
    if (image_list_.empty()) return;
    if (tags_overlay_.active()) {
        tags_overlay_.deactivate();
    } else {
        tags_overlay_.activate(image_list_.current(), image_list_.directory());
        // A filter set earlier survives the panel being closed, so refresh the
        // match counts on reopen rather than showing whatever was last cached.
        if (filter_active()) on_filter_changed();
    }
}

void AppWindow::watch_current_file() {
    file_monitor_.reset();
    if (image_list_.empty()) return;

    auto file = Gio::File::create_for_path(image_list_.current());
    try {
        file_monitor_ = file->monitor_file();
        file_monitor_->signal_changed().connect(
            [this](const Glib::RefPtr<Gio::File>&,
                   const Glib::RefPtr<Gio::File>&,
                   Gio::FileMonitor::Event event) {
                if (event == Gio::FileMonitor::Event::CHANGES_DONE_HINT ||
                    event == Gio::FileMonitor::Event::CHANGED) {
                    if (!image_list_.empty()) {
                        image_view_.load_image(image_list_.current());
                        update_title();
                    }
                }
            });
    } catch (...) {}
}

void AppWindow::update_title() {
    if (image_list_.empty()) return;
    auto pb = image_view_.get_pixbuf();
    std::string name = std::filesystem::path(image_list_.current()).filename().string();
    std::string title = name;
    if (pb) {
        title += " — " + std::to_string(pb->get_width()) + "×" + std::to_string(pb->get_height());
    }
    title += " [" + std::to_string(image_list_.index() + 1) + "/" +
             std::to_string(image_list_.size()) + "]";
    // The filter keeps working with the panel closed, so it has to be visible
    // somewhere — otherwise arrows would skip images for no apparent reason.
    if (filter_active()) {
        const auto& wanted = tags_overlay_.filter_tags();
        title += "  ⌕ ";
        bool first = true;
        for (auto& t : wanted) {
            if (!first) title += ", ";
            title += t;
            first = false;
        }
    }
    set_title(title);
}

void AppWindow::show_thumbnails() {
    thumbnail_view_.load(image_list_.files(), image_list_.index());
    stack_.set_visible_child("thumbnails");
    thumbnails_visible_ = true;
}

void AppWindow::hide_thumbnails() {
    stack_.set_visible_child("image");
    thumbnails_visible_ = false;
}

void AppWindow::save_crop(Glib::RefPtr<Gdk::Pixbuf> cropped) {
    if (!cropped || image_list_.empty()) return;
    // Save next to original with _crop suffix
    std::filesystem::path orig(image_list_.current());
    auto stem = orig.stem().string();
    auto ext = orig.extension().string();
    auto dir = orig.parent_path();
    auto out = dir / (stem + "_crop" + ext);

    std::string format = "png";
    if (ext == ".jpg" || ext == ".jpeg") format = "jpeg";
    else if (ext == ".bmp") format = "bmp";
    else if (ext == ".tiff" || ext == ".tif") format = "tiff";

    try {
        cropped->save(out.string(), format);
        std::cout << "Crop saved: " << out.string() << "\n";
    } catch (const Glib::Error& e) {
        std::cerr << "Failed to save crop: " << e.what() << "\n";
    }
}

void AppWindow::copy_path_to_clipboard() {
    if (image_list_.empty()) return;
    auto path = image_list_.current();
    get_clipboard()->set_text(path);
    flash_title("Copied: " + path);
}
