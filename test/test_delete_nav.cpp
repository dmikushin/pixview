// Formal verification for deletion navigation.
//
// Del removes the image on screen and moves to the next one. The list surgery
// behind that lives in ImageList::remove_current(), which is what this test
// pins down — the trashing itself is a one-line Gio call and is not exercised
// here (it would need a working trash mount).
//
// Contracts asserted:
//   1. Removing lands on the file that followed the deleted one.
//   2. Removing the last file wraps to the first, matching next()'s cycle.
//   3. Removing the final remaining file reports "empty" so the caller can
//      close the window instead of reading a dangling current().
//   4. size() and index() stay consistent, so navigation afterwards is not
//      off by one.
//   5. Navigation after a removal still visits every survivor exactly once.
#include "image_list.hpp"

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
    std::vector<guchar> data(w * h * 3, 0x30);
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
    auto dir = fs::temp_directory_path() / "pixview_delete_nav";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    std::vector<fs::path> files;
    for (int i = 1; i <= 4; ++i) {
        auto p = dir / (std::to_string(i) + ".jpg");
        make_jpeg(p);
        files.push_back(p);
    }

    // --- 1. removing lands on the successor.
    {
        ImageList list;
        CHECK(list.load(files[1].string()), "load on 2.jpg");
        CHECK(name_of(list.current()) == "2.jpg",
              "starts on 2.jpg, got " << name_of(list.current()));

        CHECK(list.remove_current(), "removing 2.jpg leaves images behind");
        CHECK(name_of(list.current()) == "3.jpg",
              "lands on 3.jpg after removing 2.jpg, got " << name_of(list.current()));
        // --- 4. the list shrank and the index still points at the shown file.
        CHECK(list.size() == 3, "three images remain, got " << list.size());
        CHECK(list.files()[list.index()] == list.current(),
              "index and current() agree after removal");
    }

    // --- 2. removing the last entry wraps to the first.
    {
        ImageList list;
        CHECK(list.load(files[3].string()), "load on 4.jpg");
        CHECK(name_of(list.current()) == "4.jpg",
              "starts on last file, got " << name_of(list.current()));

        CHECK(list.remove_current(), "removing the last file leaves images");
        CHECK(name_of(list.current()) == "1.jpg",
              "wraps to 1.jpg after removing the last, got " << name_of(list.current()));
        CHECK(list.index() == 0, "index wrapped to 0, got " << list.index());
    }

    // --- 5. every survivor is still reachable, exactly once per cycle.
    {
        ImageList list;
        CHECK(list.load(files[0].string()), "load on 1.jpg");
        CHECK(list.remove_current(), "remove 1.jpg");   // now 2,3,4 on 2.jpg

        std::set<std::string> seen;
        seen.insert(name_of(list.current()));
        for (int i = 0; i < 2; ++i) {
            CHECK(list.next(), "next() step " << i << " moves");
            seen.insert(name_of(list.current()));
        }
        CHECK(seen.size() == 3,
              "cycle visits all 3 survivors, saw " << seen.size());
        CHECK(seen.count("1.jpg") == 0, "deleted file is never visited again");
        // One more step must come back to the start of the cycle.
        CHECK(list.next(), "cycle wraps");
        CHECK(name_of(list.current()) == "2.jpg",
              "back to 2.jpg after a full cycle, got " << name_of(list.current()));
    }

    // --- 3. draining the list reports empty on the final removal.
    {
        ImageList list;
        CHECK(list.load(files[0].string()), "load for drain");
        int n = list.size();
        CHECK(n == 4, "four images to drain, got " << n);

        for (int i = 0; i < n - 1; ++i) {
            CHECK(list.remove_current(),
                  "removal " << i << " of " << (n - 1) << " keeps images");
            CHECK(!list.empty(), "list not empty after removal " << i);
        }
        // The last one.
        CHECK(!list.remove_current(), "final removal reports empty");
        CHECK(list.empty(), "list is empty after draining");
        CHECK(list.size() == 0, "size is zero, got " << list.size());
    }

    // Removing from an already empty list must not misbehave.
    {
        ImageList list;
        CHECK(!list.remove_current(), "removing from an empty list returns false");
    }

    fs::remove_all(dir, ec);

    if (failures) {
        std::cerr << failures << " deletion navigation check(s) FAILED\n";
        return 1;
    }
    std::cout << "OK: all deletion navigation contracts hold\n";
    return 0;
}
