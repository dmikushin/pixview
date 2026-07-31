// Formal verification for tag-filtered navigation.
//
// Covers the two pieces that make "arrows jump to the next image carrying one
// of the selected tags" work:
//   - ImageList::next_matching / prev_matching  (cyclic, predicate-driven)
//   - pixview::TagCache                          (path -> tags, OR matching)
//
// Contracts asserted here:
//   1. A single-tag filter skips non-matching files.
//   2. Multiple selected tags are OR, not AND.
//   3. Navigation wraps around the end of the directory.
//   4. When nothing else matches, position is left untouched (no freeze, no
//      silent jump to an unrelated image).
//   5. A filter matching only the current file reports "no move".
//   6. Editing a file's tags is visible to the very next navigation step.
#include "image_list.hpp"
#include "image_tags.hpp"

#include <gdk-pixbuf/gdk-pixbuf.h>

#include <filesystem>
#include <iostream>
#include <set>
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

static void make_jpeg(const fs::path& p) {
    const int w = 8, h = 8;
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

static std::string name_of(const std::string& path) {
    return fs::path(path).filename().string();
}

int main() {
    auto dir = fs::temp_directory_path() / "pixview_filter_nav";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    // Five images, sorted by name. Tags laid out so that a filter has to skip
    // over gaps and wrap around:
    //   1.jpg  red
    //   2.jpg  (none)
    //   3.jpg  blue
    //   4.jpg  (none)
    //   5.jpg  red, blue
    std::vector<fs::path> files;
    for (int i = 1; i <= 5; ++i) {
        auto p = dir / (std::to_string(i) + ".jpg");
        make_jpeg(p);
        files.push_back(p);
    }
    CHECK(pixview::write_tags(files[0].string(), {"red"}), "tag 1.jpg red");
    CHECK(pixview::write_tags(files[2].string(), {"blue"}), "tag 3.jpg blue");
    CHECK(pixview::write_tags(files[4].string(), {"red", "blue"}),
          "tag 5.jpg red+blue");

    pixview::TagCache cache;
    cache.rebuild(dir.string());

    auto filter_for = [&cache](const std::set<std::string>& wanted) {
        return [&cache, wanted](const std::string& path) {
            return cache.matches_any(path, wanted);
        };
    };

    ImageList list;
    CHECK(list.load(files[0].string()), "load directory");
    CHECK(list.size() == 5, "five images found, got " << list.size());
    CHECK(name_of(list.current()) == "1.jpg",
          "starts on 1.jpg, got " << name_of(list.current()));

    // --- 1. single tag skips non-matching files: 1 -> 5, not 1 -> 2.
    auto red = filter_for({"red"});
    CHECK(list.count_matching(red) == 2, "two images carry red");
    CHECK(list.next_matching(red), "next red from 1.jpg moves");
    CHECK(name_of(list.current()) == "5.jpg",
          "1.jpg -> 5.jpg skipping untagged files, got " << name_of(list.current()));

    // --- 3. wrap-around: from 5.jpg the only other red is 1.jpg.
    CHECK(list.next_matching(red), "next red from 5.jpg wraps");
    CHECK(name_of(list.current()) == "1.jpg",
          "5.jpg wraps to 1.jpg, got " << name_of(list.current()));

    // Backwards is symmetric.
    CHECK(list.prev_matching(red), "prev red wraps backwards");
    CHECK(name_of(list.current()) == "5.jpg",
          "1.jpg -> back to 5.jpg, got " << name_of(list.current()));

    // --- 2. two tags are a union, not an intersection. red|blue covers
    // 1, 3 and 5 — an AND would leave only 5.
    auto red_or_blue = filter_for({"red", "blue"});
    CHECK(list.count_matching(red_or_blue) == 3,
          "red|blue matches 3 images (OR), got " << list.count_matching(red_or_blue));

    list.go_to(0);  // back to 1.jpg
    CHECK(list.next_matching(red_or_blue), "next red|blue from 1.jpg");
    CHECK(name_of(list.current()) == "3.jpg",
          "1.jpg -> 3.jpg under OR filter, got " << name_of(list.current()));

    // --- 4. a filter nothing matches must not move the position.
    auto nobody = filter_for({"does_not_exist"});
    auto before = list.current();
    CHECK(!list.next_matching(nobody), "next with unmatched filter returns false");
    CHECK(list.current() == before, "position unchanged when nothing matches");
    CHECK(!list.prev_matching(nobody), "prev with unmatched filter returns false");
    CHECK(list.current() == before, "position still unchanged");

    // --- 5. a filter matching only the current image reports "no move"
    // rather than spinning through the directory forever.
    list.go_to(2);  // 3.jpg, the only image tagged blue but not red
    auto only_three = filter_for({"blue"});
    // blue matches 3.jpg and 5.jpg, so narrow it to a tag unique to 3.jpg.
    CHECK(pixview::write_tags(files[2].string(), {"blue", "solo"}), "add solo tag");
    cache.update(files[2].string());
    auto solo = filter_for({"solo"});
    CHECK(list.count_matching(solo) == 1, "solo matches exactly one image");
    CHECK(!list.next_matching(solo), "no move when current is the only match");
    CHECK(name_of(list.current()) == "3.jpg",
          "still on 3.jpg, got " << name_of(list.current()));
    (void)only_three;

    // --- 6. a tag written now must steer the very next navigation step.
    CHECK(pixview::write_tags(files[1].string(), {"solo"}), "tag 2.jpg solo");
    cache.update(files[1].string());
    CHECK(list.count_matching(solo) == 2, "solo now matches two images");
    CHECK(list.next_matching(solo), "freshly tagged file is reachable");
    CHECK(name_of(list.current()) == "2.jpg",
          "3.jpg -> 2.jpg after tagging, got " << name_of(list.current()));

    // A stale cache must not be consulted: matching a file the cache has never
    // seen returns false rather than guessing.
    pixview::TagCache empty_cache;
    CHECK(!empty_cache.matches_any(files[0].string(), {"red"}),
          "empty cache matches nothing");

    fs::remove_all(dir, ec);

    if (failures) {
        std::cerr << failures << " filter navigation check(s) FAILED\n";
        return 1;
    }
    std::cout << "OK: all filtered navigation contracts hold\n";
    return 0;
}
