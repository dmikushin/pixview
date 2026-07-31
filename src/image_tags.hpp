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

}  // namespace pixview
