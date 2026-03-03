#pragma once
#include <gtkmm.h>
#include <gdkmm/pixbuf.h>
#include <cairomm/cairomm.h>

class ImageView : public Gtk::DrawingArea {
public:
    ImageView();

    bool load_image(const std::string& path);
    Glib::RefPtr<Gdk::Pixbuf> get_pixbuf() const { return pixbuf_; }

    // Transforms
    void rotate_cw();
    void rotate_ccw();
    void flip_horizontal();
    void flip_vertical();
    void reset_zoom();

    // Crop
    void start_crop();
    void apply_crop();
    void cancel_crop();
    bool is_cropping() const { return cropping_; }

    // Signal emitted when crop is applied, with the cropped pixbuf
    using CropSignal = sigc::signal<void(Glib::RefPtr<Gdk::Pixbuf>)>;
    CropSignal signal_crop_applied() { return crop_applied_; }

private:
    void on_draw(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);
    void on_resize(int width, int height);

    // Scroll (zoom)
    bool on_scroll(double dx, double dy);

    // Drag (pan + crop)
    void on_drag_begin(double x, double y);
    void on_drag_update(double dx, double dy);
    void on_drag_end(double dx, double dy);

    // Compute fit scale for current widget size
    double fit_scale() const;

    // Convert widget coords to image coords
    void widget_to_image(double wx, double wy, double& ix, double& iy) const;

    Glib::RefPtr<Gdk::Pixbuf> pixbuf_;
    Glib::RefPtr<Gdk::Pixbuf> original_pixbuf_;  // before transforms

    double scale_ = 1.0;
    double offset_x_ = 0.0;
    double offset_y_ = 0.0;
    bool user_zoomed_ = false;

    // Drag state
    double drag_start_ox_ = 0.0;
    double drag_start_oy_ = 0.0;

    // Crop state
    bool cropping_ = false;
    double crop_x1_ = 0, crop_y1_ = 0, crop_x2_ = 0, crop_y2_ = 0;
    bool crop_dragging_ = false;

    int widget_width_ = 0;
    int widget_height_ = 0;

    // Mouse position tracking for zoom-around-cursor
    double mouse_x_ = 0;
    double mouse_y_ = 0;

    CropSignal crop_applied_;
};
