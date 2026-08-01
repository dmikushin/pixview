#include "image_view.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

ImageView::ImageView() {
    set_draw_func(sigc::mem_fun(*this, &ImageView::on_draw));

    // Scroll controller for zoom
    auto scroll = Gtk::EventControllerScroll::create();
    scroll->set_flags(Gtk::EventControllerScroll::Flags::VERTICAL);
    scroll->signal_scroll().connect(sigc::mem_fun(*this, &ImageView::on_scroll), false);
    add_controller(scroll);

    // Drag controller for pan/crop
    auto drag = Gtk::GestureDrag::create();
    drag->signal_drag_begin().connect(sigc::mem_fun(*this, &ImageView::on_drag_begin));
    drag->signal_drag_update().connect(sigc::mem_fun(*this, &ImageView::on_drag_update));
    drag->signal_drag_end().connect(sigc::mem_fun(*this, &ImageView::on_drag_end));
    add_controller(drag);

    // Motion controller for tracking cursor position
    auto motion = Gtk::EventControllerMotion::create();
    motion->signal_motion().connect([this](double x, double y) {
        mouse_x_ = x;
        mouse_y_ = y;
    });
    add_controller(motion);

    // Track resize
    signal_resize().connect(sigc::mem_fun(*this, &ImageView::on_resize));
}

bool ImageView::load_image(const std::string& path) {
    try {
        pixbuf_ = Gdk::Pixbuf::create_from_file(path);
    } catch (const Glib::Error& e) {
        // Say why. Failing silently leaves an empty window and a title without
        // dimensions, which looks like a broken viewer rather than an
        // unreadable file, and it hides real causes such as a missing loader.
        std::cerr << "pixview: cannot load " << path << ": " << e.what() << "\n";
        pixbuf_.reset();
        return false;
    }
    user_zoomed_ = false;
    scale_ = fit_scale();
    // Center the image
    offset_x_ = (widget_width_ - pixbuf_->get_width() * scale_) / 2.0;
    offset_y_ = (widget_height_ - pixbuf_->get_height() * scale_) / 2.0;
    cropping_ = false;
    queue_draw();
    return true;
}

double ImageView::fit_scale() const {
    if (!pixbuf_ || widget_width_ <= 0 || widget_height_ <= 0
        || pixbuf_->get_width() <= 0 || pixbuf_->get_height() <= 0) return 1.0;
    double sx = static_cast<double>(widget_width_) / pixbuf_->get_width();
    double sy = static_cast<double>(widget_height_) / pixbuf_->get_height();
    return std::min(sx, sy);  // contain: fit entirely, upscale allowed
}

void ImageView::widget_to_image(double wx, double wy, double& ix, double& iy) const {
    ix = (wx - offset_x_) / scale_;
    iy = (wy - offset_y_) / scale_;
}

void ImageView::on_resize(int width, int height) {
    widget_width_ = width;
    widget_height_ = height;
    if (!pixbuf_) return;
    if (!user_zoomed_) {
        scale_ = fit_scale();
        offset_x_ = (width - pixbuf_->get_width() * scale_) / 2.0;
        offset_y_ = (height - pixbuf_->get_height() * scale_) / 2.0;
    }
    queue_draw();
}

void ImageView::on_draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    // Dark background
    cr->set_source_rgb(0x1e / 255.0, 0x1e / 255.0, 0x1e / 255.0);
    cr->paint();

    if (!pixbuf_) return;

    cr->save();
    cr->translate(offset_x_, offset_y_);
    cr->scale(scale_, scale_);

    Gdk::Cairo::set_source_pixbuf(cr, pixbuf_, 0, 0);
    auto pattern = cr->get_source();
    cairo_pattern_set_filter(pattern->cobj(), CAIRO_FILTER_BILINEAR);
    cr->paint();
    cr->restore();

    // Draw crop rectangle
    if (cropping_ && crop_dragging_) {
        double x = std::min(crop_x1_, crop_x2_);
        double y = std::min(crop_y1_, crop_y2_);
        double w = std::abs(crop_x2_ - crop_x1_);
        double h = std::abs(crop_y2_ - crop_y1_);

        // Dim outside
        cr->set_source_rgba(0, 0, 0, 0.5);
        cr->rectangle(0, 0, width, y);
        cr->fill();
        cr->rectangle(0, y + h, width, height - y - h);
        cr->fill();
        cr->rectangle(0, y, x, h);
        cr->fill();
        cr->rectangle(x + w, y, width - x - w, h);
        cr->fill();

        // Crop border
        cr->set_source_rgb(1, 1, 1);
        cr->set_line_width(1.0);
        cr->rectangle(x, y, w, h);
        cr->stroke();
    }
}

bool ImageView::on_scroll(double /*dx*/, double dy) {
    if (!pixbuf_) return false;

    // Get cursor position relative to widget
    // dy < 0 = scroll up = zoom in
    double factor = (dy < 0) ? 1.15 : 1.0 / 1.15;

    double mx = mouse_x_;
    double my = mouse_y_;

    double new_scale = scale_ * factor;
    // Clamp
    double fs = fit_scale();
    new_scale = std::max(fs * 0.1, std::min(new_scale, 100.0));

    // Adjust offset to zoom around (mx, my)
    offset_x_ = mx - (mx - offset_x_) * (new_scale / scale_);
    offset_y_ = my - (my - offset_y_) * (new_scale / scale_);
    scale_ = new_scale;
    user_zoomed_ = true;

    queue_draw();
    return true;
}

void ImageView::on_drag_begin(double x, double y) {
    if (cropping_) {
        crop_x1_ = crop_x2_ = x;
        crop_y1_ = crop_y2_ = y;
        crop_dragging_ = true;
    } else {
        drag_start_ox_ = offset_x_;
        drag_start_oy_ = offset_y_;
    }
}

void ImageView::on_drag_update(double dx, double dy) {
    if (cropping_ && crop_dragging_) {
        crop_x2_ = crop_x1_ + dx;
        crop_y2_ = crop_y1_ + dy;
        queue_draw();
    } else {
        offset_x_ = drag_start_ox_ + dx;
        offset_y_ = drag_start_oy_ + dy;
        user_zoomed_ = true;
        queue_draw();
    }
}

void ImageView::on_drag_end(double /*dx*/, double /*dy*/) {
    // Nothing special needed
}

void ImageView::rotate_cw() {
    if (!pixbuf_) return;
    auto result = pixbuf_->rotate_simple(Gdk::Pixbuf::Rotation::CLOCKWISE);
    if (!result) return;
    pixbuf_ = result;
    user_zoomed_ = false;
    scale_ = fit_scale();
    offset_x_ = (widget_width_ - pixbuf_->get_width() * scale_) / 2.0;
    offset_y_ = (widget_height_ - pixbuf_->get_height() * scale_) / 2.0;
    queue_draw();
}

void ImageView::rotate_ccw() {
    if (!pixbuf_) return;
    auto result = pixbuf_->rotate_simple(Gdk::Pixbuf::Rotation::COUNTERCLOCKWISE);
    if (!result) return;
    pixbuf_ = result;
    user_zoomed_ = false;
    scale_ = fit_scale();
    offset_x_ = (widget_width_ - pixbuf_->get_width() * scale_) / 2.0;
    offset_y_ = (widget_height_ - pixbuf_->get_height() * scale_) / 2.0;
    queue_draw();
}

void ImageView::flip_horizontal() {
    if (!pixbuf_) return;
    auto result = pixbuf_->flip(true);
    if (!result) return;
    pixbuf_ = result;
    queue_draw();
}

void ImageView::flip_vertical() {
    if (!pixbuf_) return;
    auto result = pixbuf_->flip(false);
    if (!result) return;
    pixbuf_ = result;
    queue_draw();
}

void ImageView::reset_zoom() {
    if (!pixbuf_) return;
    user_zoomed_ = false;
    scale_ = fit_scale();
    offset_x_ = (widget_width_ - pixbuf_->get_width() * scale_) / 2.0;
    offset_y_ = (widget_height_ - pixbuf_->get_height() * scale_) / 2.0;
    queue_draw();
}

void ImageView::start_crop() {
    cropping_ = true;
    crop_dragging_ = false;
}

void ImageView::cancel_crop() {
    cropping_ = false;
    crop_dragging_ = false;
    queue_draw();
}

void ImageView::apply_crop() {
    if (!cropping_ || !crop_dragging_ || !pixbuf_) { cropping_ = false; crop_dragging_ = false; return; }

    double ix1, iy1, ix2, iy2;
    widget_to_image(std::min(crop_x1_, crop_x2_), std::min(crop_y1_, crop_y2_), ix1, iy1);
    widget_to_image(std::max(crop_x1_, crop_x2_), std::max(crop_y1_, crop_y2_), ix2, iy2);

    int pw = pixbuf_->get_width();
    int ph = pixbuf_->get_height();
    int x = std::max(0, std::min(static_cast<int>(ix1), pw - 1));
    int y = std::max(0, std::min(static_cast<int>(iy1), ph - 1));
    int w = std::max(1, std::min(static_cast<int>(ix2 - ix1), pw - x));
    int h = std::max(1, std::min(static_cast<int>(iy2 - iy1), ph - y));

    auto cropped = Gdk::Pixbuf::create_subpixbuf(pixbuf_, x, y, w, h)->copy();
    pixbuf_ = cropped;

    cropping_ = false;
    crop_dragging_ = false;

    user_zoomed_ = false;
    scale_ = fit_scale();
    offset_x_ = (widget_width_ - pixbuf_->get_width() * scale_) / 2.0;
    offset_y_ = (widget_height_ - pixbuf_->get_height() * scale_) / 2.0;

    crop_applied_.emit(pixbuf_);
    queue_draw();
}
