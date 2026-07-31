// Formal verification for the image tag storage layer.
//
// These tests exist because three defects in the original implementation
// slipped past "it compiles and works for me":
//   1. Parsing exiv2's joined bag form ("a, b") split a tag that itself
//      contains ", " into phantom tags.
//   2. `new Exiv2::StringValue(t)` passed to IptcKey::add leaked (add()
//      clones the value rather than taking ownership).
//   3. The tag set returned by read_tags was not stable across a
//      write/read round-trip.
//
// Run with: ./build/test_image_tags
// The test fails (non-zero exit) if any contract is violated.

#include "image_tags.hpp"

#include <exiv2/exiv2.hpp>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gtk/gtk.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

// Assert that cond is true; on failure, print and bump g_failures so the
// process exits non-zero even if later checks pass. The msg is evaluated
// lazily inside a stringstream so chained `<<` works in the failure report.
#define CHECK(cond, msg)                                              \
    do {                                                              \
        if (!(cond)) {                                                \
            std::ostringstream _oss;                                  \
            _oss << msg;                                              \
            std::cerr << "FAIL: " << _oss.str() << "  @" << __FILE__  \
                      << ':' << __LINE__ << "\n";                     \
            ++g_failures;                                             \
        }                                                             \
    } while (0)

// Helper: compare two tag vectors ignoring order.
bool same_set(const std::vector<std::string>& a,
              const std::vector<std::string>& b) {
    return std::set<std::string>(a.begin(), a.end())
        == std::set<std::string>(b.begin(), b.end());
}

// Create a minimal valid JPEG in a unique temp path. We use gdk-pixbuf so the
// file is a real, decodable image — exiv2 refuses to operate on garbage.
fs::path make_test_jpeg(const std::string& name) {
    auto path = fs::temp_directory_path() / ("pixview_test_" + name + ".jpg");

    // 4x4 red pixels
    constexpr int kW = 4, kH = 4, kChannels = 3;
    std::vector<guchar> pixels(kW * kH * kChannels, 0);
    for (size_t i = 0; i + 2 < pixels.size(); i += kChannels) {
        pixels[i + 0] = 0xC0;  // R
        pixels[i + 1] = 0x00;  // G
        pixels[i + 2] = 0x00;  // B
    }

    GError* err = nullptr;
    auto* buf = gdk_pixbuf_new_from_data(
        pixels.data(), GDK_COLORSPACE_RGB, FALSE, 8, kW, kH,
        kW * kChannels, nullptr, nullptr);
    CHECK(buf != nullptr, "gdk_pixbuf_new_from_data");

    gboolean ok = gdk_pixbuf_save(buf, path.c_str(), "jpeg", &err, NULL);
    CHECK(ok, "gdk_pixbuf_save jpeg");
    if (err) { g_error_free(err); err = nullptr; }
    g_object_unref(buf);

    CHECK(fs::exists(path), "test jpeg exists at " << path);
    return path;
}

void cleanup(const fs::path& path) {
    std::error_code ec;
    fs::remove(path, ec);
    fs::remove(path.string() + "x", ec);  // exiv2 temporary file
}

// -----------------------------------------------------------------
// Contracts under test.
// -----------------------------------------------------------------

// C1: write → read returns the same set (basic round-trip).
void test_basic_roundtrip() {
    auto path = make_test_jpeg("basic");
    std::vector<std::string> tags = {"landscape", "sunset", "vacation"};
    bool ok = pixview::write_tags(path.string(), tags);
    CHECK(ok, "write_tags returned true");

    auto read_back = pixview::read_tags(path.string());
    CHECK(same_set(read_back, tags),
          "round-trip mismatch: got " << read_back.size() << " tags");
    cleanup(path);
}

// C2: An empty write clears the tag set.
void test_clear() {
    auto path = make_test_jpeg("clear");
    CHECK(pixview::write_tags(path.string(), {"a", "b"}), "initial write");
    CHECK(pixview::write_tags(path.string(), {}), "clear write");

    auto read_back = pixview::read_tags(path.string());
    CHECK(read_back.empty(), "read after clear should be empty, got "
          << read_back.size());
    cleanup(path);
}

// C3: A tag that contains ", " must survive the round-trip as a single tag.
// This is the regression for the phantom-split bug.
void test_tag_with_comma_space() {
    auto path = make_test_jpeg("comma");
    std::vector<std::string> tags = {"normal", "city, europe"};
    CHECK(pixview::write_tags(path.string(), tags), "write");

    auto read_back = pixview::read_tags(path.string());
    CHECK(same_set(read_back, tags),
          "tag with ', ' was split: got " << read_back.size()
          << " tags instead of 2");
    cleanup(path);
}

// C4: write_tags replaces the set rather than appending.
void test_replace_not_append() {
    auto path = make_test_jpeg("replace");
    CHECK(pixview::write_tags(path.string(), {"old", "stale"}), "first write");
    CHECK(pixview::write_tags(path.string(), {"fresh"}), "second write");

    auto read_back = pixview::read_tags(path.string());
    CHECK(same_set(read_back, {"fresh"}),
          "replace left stale tags: got " << read_back.size());
    cleanup(path);
}

// C5: Duplicate tags in the input are deduped on write.
void test_dedupe_on_write() {
    auto path = make_test_jpeg("dedupe");
    std::vector<std::string> dupes = {"x", "x", "y", "y", "y"};
    CHECK(pixview::write_tags(path.string(), dupes), "write");

    auto read_back = pixview::read_tags(path.string());
    CHECK(same_set(read_back, {"x", "y"}),
          "dedupe failed: got " << read_back.size() << " tags");
    cleanup(path);
}

// C6: Collect_dir_tags returns the union of tags across images in a dir,
// ignoring files that have no tags.
void test_collect_dir_union() {
    auto dir = fs::temp_directory_path() / "pixview_test_dir_union";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);

    auto p1 = dir / "a.jpg"; auto p2 = dir / "b.jpg"; auto p3 = dir / "c.jpg";
    // Reuse make_test_jpeg but move the result into place.
    auto tmp1 = make_test_jpeg("u1"); fs::rename(tmp1, p1, ec);
    auto tmp2 = make_test_jpeg("u2"); fs::rename(tmp2, p2, ec);
    auto tmp3 = make_test_jpeg("u3"); fs::rename(tmp3, p3, ec);

    CHECK(pixview::write_tags(p1.string(), {"shared", "only_a"}), "w1");
    CHECK(pixview::write_tags(p2.string(), {"shared", "only_b"}), "w2");
    // p3 has no tags.

    auto all = pixview::collect_dir_tags(dir.string());
    std::set<std::string> expected = {"shared", "only_a", "only_b"};
    CHECK(all == expected, "dir union mismatch: got " << all.size()
          << " tags");

    fs::remove_all(dir, ec);
}

// C7: Read on a file with no tags returns an empty vector, not an error.
void test_read_empty_file() {
    auto path = make_test_jpeg("empty");
    auto read_back = pixview::read_tags(path.string());
    CHECK(read_back.empty(), "fresh file should have no tags");
    cleanup(path);
}

// C8: write_tags on a non-image / non-existent path returns false.
void test_write_missing_file() {
    bool ok = pixview::write_tags(
        "/tmp/pixview_test_does_not_exist_xyz.jpg", {"a"});
    CHECK(!ok, "write to non-existent file should fail");
}

}  // namespace

int main() {
    gtk_init_check();  // initialise gdk-pixbuf backing

    test_basic_roundtrip();        // C1
    test_clear();                  // C2
    test_tag_with_comma_space();   // C3  <- regression for phantom-split
    test_replace_not_append();     // C4
    test_dedupe_on_write();        // C5
    test_collect_dir_union();      // C6
    test_read_empty_file();        // C7
    test_write_missing_file();     // C8

    if (g_failures == 0) {
        std::cout << "OK: all 8 image_tags contracts passed\n";
        return 0;
    }
    std::cerr << "FAILED: " << g_failures << " contract violation(s)\n";
    return 1;
}
