// Formal verification for the tags panel and the navigation filter, driven
// through the real user interface.
//
// Why this test exists
// --------------------
// Everything below the widgets (tag storage, filtered stepping, deletion) is
// covered by headless unit tests. The panel itself was not, and the excuse —
// "GTK4 does not come up under Xvfb" — turned out to be a wrong diagnosis: the
// window came up fine, it simply never received keyboard focus. So the UI is
// testable, and this file closes that gap.
//
// How it drives the UI
// --------------------
// The real AppWindow is instantiated in-process and presented on a private
// Xvfb display. Input is delivered as genuine X11 events through the XTEST
// extension, so keys travel the exact path a user's keys travel: X server ->
// GDK -> the window's CAPTURE-phase key controller. Nothing is faked at the
// signal level.
//
// Clicks need a screen position. Rather than guessing FlowBox arithmetic, the
// position is asked of GTK itself (Widget::compute_bounds against the toplevel)
// and translated to root coordinates via XTranslateCoordinates. Widgets are
// located by label / CSS class, never by index, so re-arranging the panel does
// not silently retarget a click.
//
// Assertions are made against observable state only: the window title (which
// carries the current file, its index, and the active filter) and the tags
// actually written into the image files, read back with read_tags().
//
// Contracts asserted
// ------------------
//   1.  Shift+T opens the panel; Esc closes it; Shift+T re-opens it.
//   2.  While the new-tag field holds text the arrows belong to the text
//       cursor, not to navigation, so a mistyped tag can still be edited.
//   3.  Typing a new tag and pressing Enter writes it to the current image and
//       creates a chip for it.
//   4.  Right arrow moves to the next image while the panel stays open, and the
//       chips follow the new image.
//   5.  Clicking a chip assigns that tag to the image on screen (verified by
//       re-reading the file, not by looking at the widget).
//   6.  Clicking a chip again removes the tag from the file.
//   7.  Clicking the funnel puts the tag in the title as "⌕ tag" and reveals
//       the summary row.
//   8.  With the filter on, the arrow skips images that do not match: the index
//       in the title jumps by more than one.
//   9.  Clear drops the filter, and the title loses the funnel marker.
//  10.  The filter survives closing the panel: arrows keep skipping afterwards.
//
// Every one of these was mutation-tested — each was made to fail by a
// one-line change to the production code before being trusted.
#include "app_window.hpp"
#include "image_tags.hpp"

#include <gtkmm.h>
#include <gdk/x11/gdkx.h>

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(cond, msg)                                        \
    do {                                                        \
        if (!(cond)) {                                          \
            std::cerr << "FAIL: " << msg << "\n";               \
            ++failures;                                         \
        }                                                       \
    } while (0)

// ---------------------------------------------------------------- fixtures

static void make_jpeg(const fs::path& p) {
    const int w = 64, h = 64;
    std::vector<guchar> data(w * h * 3, 0x40);
    auto* buf = gdk_pixbuf_new_from_data(data.data(), GDK_COLORSPACE_RGB, FALSE,
                                         8, w, h, w * 3, nullptr, nullptr);
    GError* err = nullptr;
    gdk_pixbuf_save(buf, p.c_str(), "jpeg", &err, "quality", "90", nullptr);
    if (err) {
        std::cerr << "jpeg save failed: " << err->message << "\n";
        g_error_free(err);
        ++failures;
    }
    g_object_unref(buf);
}

// ------------------------------------------------------------ event pump

// Run the GTK main loop for `ms` milliseconds. The test body is linear rather
// than a chain of idle callbacks, so after each synthetic event we hand control
// back to the loop explicitly and let it settle.
static void pump(int ms) {
    auto ctx = Glib::MainContext::get_default();
    gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
    do {
        while (ctx->pending()) ctx->iteration(false);
        g_usleep(2000);
    } while (g_get_monotonic_time() < end);
}

// ------------------------------------------------------------- X plumbing

static Display*  dpy = nullptr;
static ::Window  xwin = 0;

static void x_key(KeySym sym, bool shift = false) {
    KeyCode kc = XKeysymToKeycode(dpy, sym);
    if (kc == 0) {
        std::cerr << "FAIL: no keycode for keysym " << sym << "\n";
        ++failures;
        return;
    }
    KeyCode shift_kc = XKeysymToKeycode(dpy, XK_Shift_L);
    if (shift) XTestFakeKeyEvent(dpy, shift_kc, True, 0);
    XTestFakeKeyEvent(dpy, kc, True, 0);
    XTestFakeKeyEvent(dpy, kc, False, 0);
    if (shift) XTestFakeKeyEvent(dpy, shift_kc, False, 0);
    XFlush(dpy);
    pump(220);
}

static void x_type(const std::string& text) {
    for (char c : text) x_key(static_cast<KeySym>(c));
}

// Click the centre of `w`. The position comes from GTK's own layout, so the
// test cannot drift out of sync with the panel's arrangement.
static void x_click(Gtk::Widget& w, Gtk::Widget& toplevel) {
    // A widget that is not on screen has no meaningful click target. Say so
    // loudly: silently clicking empty space would make the following assertion
    // fail for the wrong reason.
    if (!w.is_visible()) {
        std::cerr << "FAIL: attempted to click a widget that is not visible\n";
        ++failures;
        return;
    }
    auto bounds = w.compute_bounds(toplevel);
    if (!bounds || bounds->get_width() < 1 || bounds->get_height() < 1) {
        std::cerr << "FAIL: widget has no clickable bounds (not realized?)\n";
        ++failures;
        return;
    }
    int wx = static_cast<int>(bounds->get_x() + bounds->get_width() / 2);
    int wy = static_cast<int>(bounds->get_y() + bounds->get_height() / 2);

    int rx = 0, ry = 0;
    ::Window child = 0;
    XTranslateCoordinates(dpy, xwin, DefaultRootWindow(dpy), wx, wy,
                          &rx, &ry, &child);

    XTestFakeMotionEvent(dpy, -1, rx, ry, 0);
    XFlush(dpy);
    pump(80);
    XTestFakeButtonEvent(dpy, 1, True, 0);
    XTestFakeButtonEvent(dpy, 1, False, 0);
    XFlush(dpy);
    pump(320);
}

// --------------------------------------------------------- widget lookup

static void walk(Gtk::Widget& w, const std::function<void(Gtk::Widget&)>& fn) {
    fn(w);
    for (auto* c = w.get_first_child(); c; c = c->get_next_sibling()) walk(*c, fn);
}

static Gtk::Widget* find_by_css(Gtk::Widget& root, const Glib::ustring& cls) {
    Gtk::Widget* found = nullptr;
    walk(root, [&](Gtk::Widget& w) {
        if (!found && w.has_css_class(cls)) found = &w;
    });
    return found;
}

// The chip's assignment control carries the tag as its label; the funnel is its
// left-hand sibling inside the same box.
static Gtk::ToggleButton* find_chip(Gtk::Widget& root, const Glib::ustring& tag) {
    Gtk::ToggleButton* found = nullptr;
    walk(root, [&](Gtk::Widget& w) {
        if (found) return;
        auto* tb = dynamic_cast<Gtk::ToggleButton*>(&w);
        if (tb && tb->has_css_class("tag-chip") && tb->get_label() == tag) found = tb;
    });
    return found;
}

static Gtk::ToggleButton* find_funnel(Gtk::Widget& root, const Glib::ustring& tag) {
    auto* chip = find_chip(root, tag);
    if (!chip) return nullptr;
    auto* box = chip->get_parent();
    if (!box) return nullptr;
    return dynamic_cast<Gtk::ToggleButton*>(box->get_first_child());
}

static Gtk::Button* find_button(Gtk::Widget& root, const Glib::ustring& label) {
    Gtk::Button* found = nullptr;
    walk(root, [&](Gtk::Widget& w) {
        if (found) return;
        auto* b = dynamic_cast<Gtk::Button*>(&w);
        if (b && !dynamic_cast<Gtk::ToggleButton*>(&w) && b->get_label() == label)
            found = b;
    });
    return found;
}

// ------------------------------------------------------------- observables

static std::string title_of(Gtk::Window& win) {
    return win.get_title().raw();
}

// "a.jpg — 64×64 [1/4]" -> "a.jpg"
static std::string shown_file(Gtk::Window& win) {
    auto t = title_of(win);
    auto sep = t.find(" \xE2\x80\x94 ");          // em dash
    if (sep == std::string::npos) sep = t.find(" [");
    return sep == std::string::npos ? t : t.substr(0, sep);
}

// "a.jpg — 64×64 [1/4]" -> 1
static int shown_index(Gtk::Window& win) {
    auto t = title_of(win);
    auto open = t.rfind('[');
    auto slash = t.find('/', open == std::string::npos ? 0 : open);
    if (open == std::string::npos || slash == std::string::npos) return -1;
    return std::stoi(t.substr(open + 1, slash - open - 1));
}

static bool has_tag(const fs::path& p, const std::string& tag) {
    auto tags = pixview::read_tags(p.string());
    return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

// ------------------------------------------------------------------- main

int main() {
    // No display: this suite is meaningless. 77 is meson's "skip" code, so a
    // headless CI reports SKIP instead of a spurious failure.
    if (Glib::getenv("DISPLAY").empty()) {
        std::cerr << "no DISPLAY, skipping UI suite\n";
        return 77;
    }

    auto dir = fs::temp_directory_path() / "pixview_ui_tags";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    const std::vector<std::string> names = {"a.jpg", "b.jpg", "c.jpg", "d.jpg"};
    for (auto& n : names) make_jpeg(dir / n);

    auto app = Gtk::Application::create("org.pixview.uitest",
                                        Gio::Application::Flags::NON_UNIQUE);
    // Registering emits ::startup, which is what initialises GTK. Without it the
    // window below could not create its CSS provider.
    app->register_application();

    auto* win = new AppWindow();
    app->add_window(*win);
    win->set_default_size(1000, 700);
    win->open_file((dir / "a.jpg").string());
    win->present();
    pump(900);

    dpy = gdk_x11_display_get_xdisplay(
        Gdk::Display::get_default()->gobj());
    auto* surface = gtk_native_get_surface(GTK_NATIVE(win->gobj()));
    CHECK(surface != nullptr, "toplevel has a GdkSurface");
    if (!surface) return 1;
    xwin = gdk_x11_surface_get_xid(GDK_X11_SURFACE(surface));

    int event_base = 0, error_base = 0, major = 0, minor = 0;
    CHECK(XTestQueryExtension(dpy, &event_base, &error_base, &major, &minor),
          "XTEST extension is available");

    // Xvfb runs without a window manager, so nothing hands the window keyboard
    // focus. Do it explicitly — this is exactly the step whose absence produced
    // the earlier "GTK4 doesn't work under Xvfb" misdiagnosis.
    XSetInputFocus(dpy, xwin, RevertToParent, CurrentTime);
    XFlush(dpy);
    pump(300);

    CHECK(shown_file(*win) == "a.jpg",
          "starts on a.jpg, title is '" << title_of(*win) << "'");

    auto* panel = find_by_css(*win, "tags-panel");
    CHECK(panel != nullptr, "the tags panel exists in the widget tree");
    if (!panel) return 1;
    CHECK(!panel->get_visible(), "panel starts hidden");

    // --- 1. Shift+T opens the panel.
    x_key(XK_t, /*shift=*/true);
    CHECK(panel->get_visible(), "Shift+T shows the panel");

    // --- 1b. Esc closes it, and Shift+T brings it back.
    x_key(XK_Escape);
    CHECK(!panel->get_visible(), "Esc hides the panel");
    x_key(XK_t, /*shift=*/true);
    CHECK(panel->get_visible(), "Shift+T re-opens the panel");

    // --- 2. Typing a tag and pressing Enter writes it and creates a chip.
    // Half-way through, check that the arrows still belong to the text cursor:
    // the window claims Left/Right for navigation only while the field is
    // empty, otherwise a word could not be edited once mistyped.
    x_type("sun");
    auto* field = dynamic_cast<Gtk::Entry*>(find_by_css(*win, "tag-entry"));
    CHECK(field != nullptr, "the new-tag entry is reachable");
    x_key(XK_Left);
    CHECK(shown_file(*win) == "a.jpg",
          "an arrow mid-word does not navigate, title is '" << title_of(*win) << "'");
    CHECK(field && field->get_text() == "sun",
          "the half-typed tag survived the arrow key");
    x_key(XK_End);
    x_type("set");
    CHECK(field && field->get_text() == "sunset",
          "the field holds the full tag, got '"
              << (field ? field->get_text().raw() : std::string("<none>")) << "'");
    x_key(XK_Return);
    pump(300);
    CHECK(has_tag(dir / "a.jpg", "sunset"),
          "Enter wrote 'sunset' into a.jpg");
    auto* chip = find_chip(*win, "sunset");
    CHECK(chip != nullptr, "a chip appeared for the new tag");
    CHECK(chip && chip->get_active(), "the new chip shows as assigned");

    // --- 3. Right arrow steps to the next image with the panel still open.
    x_key(XK_Right);
    CHECK(shown_file(*win) == "b.jpg",
          "Right moves to b.jpg, title is '" << title_of(*win) << "'");
    CHECK(panel->get_visible(), "the panel stays open across navigation");
    auto* chip_b = find_chip(*win, "sunset");
    CHECK(chip_b != nullptr, "the tag is still offered on the next image");
    CHECK(chip_b && !chip_b->get_active(),
          "the chip is unchecked on an image that does not carry the tag");

    // --- 4. Clicking a chip assigns the tag to the file on screen.
    x_key(XK_Right);
    CHECK(shown_file(*win) == "c.jpg",
          "Right again moves to c.jpg, title is '" << title_of(*win) << "'");
    auto* chip_c = find_chip(*win, "sunset");
    CHECK(chip_c != nullptr, "chip present on c.jpg");
    if (chip_c) {
        x_click(*chip_c, *win);
        CHECK(has_tag(dir / "c.jpg", "sunset"),
              "clicking the chip wrote 'sunset' into c.jpg");
        CHECK(!has_tag(dir / "b.jpg", "sunset"),
              "the click did not touch the neighbouring image");
    }

    // --- 5. Clicking again takes the tag off.
    {
        auto* again = find_chip(*win, "sunset");
        CHECK(again != nullptr, "chip still present after assignment");
        if (again) {
            x_click(*again, *win);
            CHECK(!has_tag(dir / "c.jpg", "sunset"),
                  "a second click removed 'sunset' from c.jpg");
            // Put it back: the filter contracts below need c.jpg tagged.
            auto* back = find_chip(*win, "sunset");
            if (back) x_click(*back, *win);
            CHECK(has_tag(dir / "c.jpg", "sunset"),
                  "'sunset' restored on c.jpg for the filter checks");
        }
    }

    // At this point a.jpg and c.jpg carry 'sunset'; b.jpg and d.jpg do not.
    CHECK(has_tag(dir / "a.jpg", "sunset"), "a.jpg still tagged");
    CHECK(!has_tag(dir / "d.jpg", "sunset"), "d.jpg untagged");

    // --- 6. The funnel turns the tag into a navigation filter.
    auto* funnel = find_funnel(*win, "sunset");
    CHECK(funnel != nullptr, "the chip has a funnel control");
    if (funnel) {
        x_click(*funnel, *win);
        CHECK(title_of(*win).find("\xE2\x8C\x95 sunset") != std::string::npos,
              "the title advertises the filter, got '" << title_of(*win) << "'");
    }

    // --- 7. Arrows skip the images the filter rejects.
    CHECK(shown_index(*win) == 3,
          "still on c.jpg (index 3), got " << shown_index(*win));
    x_key(XK_Right);
    CHECK(shown_file(*win) == "a.jpg",
          "filtered Right wraps past d.jpg to a.jpg, title is '"
              << title_of(*win) << "'");
    x_key(XK_Right);
    CHECK(shown_file(*win) == "c.jpg",
          "filtered Right skips b.jpg and lands on c.jpg, title is '"
              << title_of(*win) << "'");
    CHECK(shown_index(*win) == 3,
          "the index jumped by two, not one, got " << shown_index(*win));

    // --- 8. Clear drops the filter.
    auto* clear = find_button(*win, "Clear");
    CHECK(clear != nullptr, "the summary row offers a Clear button");
    // The row is hidden while nothing is filtered, so its visibility is itself
    // a contract: it must have appeared when the funnel went on.
    CHECK(clear && clear->is_visible(),
          "the summary row became visible once a filter was set");
    if (clear && clear->is_visible()) {
        x_click(*clear, *win);
        CHECK(title_of(*win).find("\xE2\x8C\x95") == std::string::npos,
              "the funnel marker left the title, got '" << title_of(*win) << "'");
        x_key(XK_Right);
        CHECK(shown_file(*win) == "d.jpg",
              "unfiltered Right visits d.jpg again, title is '"
                  << title_of(*win) << "'");
    }

    // --- 9. The filter survives the panel being closed.
    {
        auto* f = find_funnel(*win, "sunset");
        CHECK(f != nullptr, "funnel still reachable");
        if (f) {
            x_click(*f, *win);
            CHECK(title_of(*win).find("\xE2\x8C\x95 sunset") != std::string::npos,
                  "filter is back on, got '" << title_of(*win) << "'");
        }
        x_key(XK_t, /*shift=*/true);
        CHECK(!panel->get_visible(), "Shift+T closed the panel");
        CHECK(title_of(*win).find("\xE2\x8C\x95 sunset") != std::string::npos,
              "the filter is still advertised with the panel closed, got '"
                  << title_of(*win) << "'");
        // Stepping has to land somewhere the unfiltered walk would not, or the
        // check proves nothing. From d.jpg both walks reach a.jpg, so take one
        // more step: filtered that is c.jpg, unfiltered it would be b.jpg.
        x_key(XK_Right);
        CHECK(shown_file(*win) == "a.jpg",
              "first filtered step with the panel closed, title is '"
                  << title_of(*win) << "'");
        x_key(XK_Right);
        CHECK(shown_file(*win) == "c.jpg",
              "the closed panel still skips b.jpg, title is '"
                  << title_of(*win) << "'");
    }

    win->set_visible(false);
    pump(100);
    delete win;
    fs::remove_all(dir, ec);

    if (failures) {
        std::cerr << failures << " UI check(s) FAILED\n";
        return 1;
    }
    std::cout << "OK: all tags panel and filter UI contracts hold\n";
    return 0;
}
