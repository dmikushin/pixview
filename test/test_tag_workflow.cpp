// Scenario check for the tagging workflow, at the data layer that the overlay
// drives (no GUI needed):
//
//   1. open first image, activate tags, create tag "vacation", assign it
//   2. press Right -> second image
//   3. expect: "vacation" chip is still offered, unchecked
//   4. assign it with one click, plus create a second tag
//   5. expect: both tags offered on a third image
//
// This mirrors TagsOverlay's own state transitions:
//   activate()          -> load_current_tags + load_dir_universe
//   on_entry_activate() -> write + dir_universe_.insert(tag)
//   set_current_path()  -> load_current_tags + rebuild_chips
//   rebuild_chips()     -> shown = dir_universe_ ∪ current_tags_
#include "image_tags.hpp"
#include <filesystem>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(cond, msg)                                                    \
    do {                                                                    \
        if (!(cond)) {                                                      \
            std::cerr << "FAIL: " << msg << "  (" #cond ")\n";              \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

// Mirror of TagsOverlay's chip-rendering rule.
static std::set<std::string> chips_shown(const std::set<std::string>& universe,
                                         const std::vector<std::string>& current) {
    std::set<std::string> shown = universe;
    shown.insert(current.begin(), current.end());
    return shown;
}

static void make_jpeg(const fs::path& p) {
    const int w = 8, h = 8;
    std::vector<guchar> data(w * h * 3, 0x50);
    auto* buf = gdk_pixbuf_new_from_data(data.data(), GDK_COLORSPACE_RGB, FALSE,
                                         8, w, h, w * 3, nullptr, nullptr);
    GError* err = nullptr;
    gdk_pixbuf_save(buf, p.c_str(), "jpeg", &err, "quality", "90", nullptr);
    if (err) { std::cerr << "jpeg save: " << err->message << "\n"; g_error_free(err); ++failures; }
    g_object_unref(buf);
}

int main() {
    auto dir = fs::temp_directory_path() / "pixview_scenario";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    auto a = dir / "1.jpg", b = dir / "2.jpg", c = dir / "3.jpg";
    make_jpeg(a); make_jpeg(b); make_jpeg(c);

    // --- Step 1: activate on the first image, create and assign "vacation".
    std::vector<std::string> current = pixview::read_tags(a.string());
    std::set<std::string> universe = pixview::collect_dir_tags(dir.string());
    CHECK(current.empty(), "first image starts with no tags");
    CHECK(universe.empty(), "directory starts with no tags");

    current.push_back("vacation");
    CHECK(pixview::write_tags(a.string(), current), "write vacation to image 1");
    universe.insert("vacation");  // what on_entry_activate() does

    auto shown = chips_shown(universe, current);
    CHECK(shown.count("vacation") == 1, "vacation chip visible on image 1");

    // --- Step 2: Right arrow -> image 2. Universe stays cached.
    current = pixview::read_tags(b.string());
    shown = chips_shown(universe, current);
    CHECK(current.empty(), "image 2 has no tags yet");
    CHECK(shown.count("vacation") == 1,
          "vacation chip STILL OFFERED on image 2 (one click to assign)");

    // --- Step 3: one click assigns it, then a second tag is typed.
    current.push_back("vacation");
    CHECK(pixview::write_tags(b.string(), current), "assign vacation to image 2");
    current.push_back("beach");
    CHECK(pixview::write_tags(b.string(), current), "add beach to image 2");
    universe.insert("beach");

    auto back = pixview::read_tags(b.string());
    CHECK(back.size() == 2, "image 2 carries both tags, got " << back.size());

    // --- Step 4: Right arrow -> image 3, both tags must be offered.
    current = pixview::read_tags(c.string());
    shown = chips_shown(universe, current);
    CHECK(shown.count("vacation") == 1, "vacation offered on image 3");
    CHECK(shown.count("beach") == 1, "beach offered on image 3");
    CHECK(current.empty(), "image 3 has nothing assigned yet");

    // --- Step 5: a fresh activate() (panel reopened) rediscovers both from disk.
    auto rescanned = pixview::collect_dir_tags(dir.string());
    CHECK(rescanned.count("vacation") == 1, "vacation survives a rescan");
    CHECK(rescanned.count("beach") == 1, "beach survives a rescan");

    // --- Step 6: a tag present ONLY on the current image, and absent from the
    // cached universe, must still get a chip. This is what the union in
    // rebuild_chips() exists for: without it the tag would be assigned to the
    // file yet invisible (and thus impossible to un-assign) in the panel.
    CHECK(pixview::write_tags(c.string(), {"orphan"}), "write orphan to image 3");
    std::set<std::string> stale_universe = {"vacation", "beach"};  // no "orphan"
    auto only_here = pixview::read_tags(c.string());
    shown = chips_shown(stale_universe, only_here);
    CHECK(shown.count("orphan") == 1,
          "tag present only on the current image still gets a chip");

    fs::remove_all(dir, ec);

    if (failures) {
        std::cerr << failures << " scenario check(s) FAILED\n";
        return 1;
    }
    std::cout << "OK: tagging workflow scenario holds\n";
    return 0;
}
