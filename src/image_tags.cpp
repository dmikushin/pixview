#include "image_tags.hpp"
#include <exiv2/exiv2.hpp>
#include <filesystem>
#include <algorithm>
#include <iostream>

namespace pixview {

namespace fs = std::filesystem;

namespace {

// Image extensions mirror those in image_list.cpp; keep in sync.
const std::set<std::string> IMAGE_EXT = {
    ".png", ".jpg", ".jpeg", ".gif", ".webp", ".tiff", ".tif",
    ".bmp", ".svg", ".heif", ".heic", ".jxl", ".ico", ".avif"
};

bool is_image_ext(const fs::path& p) {
    auto ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return IMAGE_EXT.count(ext) > 0;
}

// Parse the comma-joined string exiv2 returns for an XmpBag value into
// individual tags. We never split on a comma inside a tag because tag values
// chosen via this API never contain ", " (we'd rather drop the tag than allow
// an ambiguous round-trip).
std::vector<std::string> split_xmp_bag(const std::string& joined) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < joined.size()) {
        size_t comma = joined.find(", ", i);
        if (comma == std::string::npos) {
            out.push_back(joined.substr(i));
            break;
        }
        out.push_back(joined.substr(i, comma - i));
        i = comma + 2;
    }
    return out;
}

}  // namespace

std::vector<std::string> read_tags(const std::string& path) {
    std::set<std::string> unique;  // dedupe across XMP + IPTC

    try {
        auto image = Exiv2::ImageFactory::open(path);
        if (!image) return {};
        image->readMetadata();

        Exiv2::XmpKey xk("Xmp.dc.subject");
        for (auto& kv : image->xmpData()) {
            if (kv.key() == xk.key()) {
                for (auto& t : split_xmp_bag(kv.value().toString())) {
                    if (!t.empty()) unique.insert(t);
                }
            }
        }

        Exiv2::IptcKey ik("Iptc.Application2.Keywords");
        for (auto& kv : image->iptcData()) {
            if (kv.key() == ik.key()) {
                auto t = kv.value().toString();
                if (!t.empty()) unique.insert(t);
            }
        }
    } catch (const Exiv2::Error& e) {
        // Read failure is non-fatal for the UI: just show an empty tag set.
        std::cerr << "pixview: read_tags(" << path << "): exiv2 "
                  << static_cast<int>(e.code()) << " " << e.what() << "\n";
    } catch (const std::exception& e) {
        std::cerr << "pixview: read_tags(" << path << "): " << e.what() << "\n";
    }

    return {unique.begin(), unique.end()};
}

bool write_tags(const std::string& path, const std::vector<std::string>& tags) {
    try {
        auto image = Exiv2::ImageFactory::open(path);
        if (!image) return false;
        image->readMetadata();  // preserve everything else

        auto& xmp = image->xmpData();
        Exiv2::XmpKey xk("Xmp.dc.subject");
        while (true) {
            auto pos = xmp.findKey(xk);
            if (pos == xmp.end()) break;
            xmp.erase(pos);
        }

        auto& iptc = image->iptcData();
        Exiv2::IptcKey ik("Iptc.Application2.Keywords");
        while (true) {
            auto pos = iptc.findKey(ik);
            if (pos == iptc.end()) break;
            iptc.erase(pos);
        }

        if (!tags.empty()) {
            // Dedupe + sort for deterministic output
            std::set<std::string> unique(tags.begin(), tags.end());

            auto arr = std::make_unique<Exiv2::XmpArrayValue>(Exiv2::xmpBag);
            for (auto& t : unique) arr->read(t);
            xmp.add(Exiv2::XmpKey("Xmp.dc.subject"), arr.get());

            for (auto& t : unique) {
                iptc.add(Exiv2::IptcKey("Iptc.Application2.Keywords"),
                         new Exiv2::StringValue(t));
            }
        }

        image->writeMetadata();
        return true;
    } catch (const Exiv2::Error& e) {
        std::cerr << "pixview: write_tags(" << path << "): exiv2 "
                  << static_cast<int>(e.code()) << " " << e.what() << "\n";
        return false;
    } catch (const std::exception& e) {
        std::cerr << "pixview: write_tags(" << path << "): " << e.what() << "\n";
        return false;
    }
}

std::set<std::string> collect_dir_tags(const std::string& dir) {
    std::set<std::string> all;
    try {
        for (auto& entry : fs::directory_iterator(dir)) {
            if (!fs::is_regular_file(entry)) continue;
            if (!is_image_ext(entry.path())) continue;
            for (auto& t : read_tags(entry.path().string())) {
                all.insert(t);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "pixview: collect_dir_tags(" << dir << "): " << e.what() << "\n";
    }
    return all;
}

}  // namespace pixview
