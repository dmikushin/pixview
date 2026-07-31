#pragma once
// Image tag storage layer.
//
// Tags are stored as metadata inside the image file itself, synchronized across
// two standard locations:
//   - XMP  dc:subject       (RDF Bag, read by Lightroom/digiKam/Explorer)
//   - IPTC Application2.Keywords (repeated field, legacy but universally supported)
//
// Keeping both in sync matches what digiKam and Adobe products do: readers that
// only understand one of the two still see the full tag set.
//
// Storage failures (read-only FS, unsupported format, etc.) are reported via
// the bool return of write_tags; read_tags silently returns whatever it found.

#include <string>
#include <vector>
#include <set>
#include <map>

namespace pixview {

// Read the tag set for a single image. Returns the union of XMP dc.subject
// and IPTC Application2.Keywords, de-duplicated, order unspecified.
std::vector<std::string> read_tags(const std::string& path);

// Replace the full tag set on a single image. Writes both XMP and IPTC
// atomically (single exiv2 writeMetadata call). Returns false on write error.
bool write_tags(const std::string& path, const std::vector<std::string>& tags);

// Collect the union of all tags across all readable images in `dir`.
// Files that cannot be read are silently skipped.
std::set<std::string> collect_dir_tags(const std::string& dir);

// Per-file tag cache backing tag-filtered navigation.
//
// Answering "does this file carry one of the selected tags?" straight from
// disk would re-read metadata on every arrow press. Scanning a directory once
// is cheap (~9 ms for 300 JPEGs), so the cache is filled up front and then
// only patched for files whose tags we ourselves rewrite.
class TagCache {
public:
    // Populate from `dir`, discarding any previous contents.
    void rebuild(const std::string& dir);

    // Refresh a single file after its tags were rewritten.
    void update(const std::string& path);

    // Drop a file from the cache, e.g. after it was deleted.
    void forget(const std::string& path) { tags_.erase(path); }

    // True when `path` carries at least one tag in `wanted` (set union, i.e.
    // OR). An empty `wanted` matches nothing — callers treat "no tags selected"
    // as "filter off" and should not consult the cache at all.
    bool matches_any(const std::string& path,
                     const std::set<std::string>& wanted) const;

    void clear() { tags_.clear(); }
    bool empty() const { return tags_.empty(); }

private:
    std::map<std::string, std::set<std::string>> tags_;
};

}  // namespace pixview
