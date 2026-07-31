#include "image_list.hpp"
#include <algorithm>
#include <set>

namespace fs = std::filesystem;

static const std::set<std::string> IMAGE_EXTENSIONS = {
    ".png", ".jpg", ".jpeg", ".gif", ".webp", ".tiff", ".tif",
    ".bmp", ".svg", ".heif", ".heic", ".jxl", ".ico", ".avif"
};

bool ImageList::is_image(const fs::path& p) {
    if (!fs::is_regular_file(p)) return false;
    auto ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return IMAGE_EXTENSIONS.count(ext) > 0;
}

bool ImageList::load(const std::string& file_path) {
    files_.clear();
    index_ = 0;

    try {
        fs::path fp = fs::canonical(file_path);
        dir_ = fp.parent_path().string();

        for (auto& entry : fs::directory_iterator(dir_)) {
            if (is_image(entry.path())) {
                files_.push_back(entry.path().string());
            }
        }

        std::sort(files_.begin(), files_.end());

        auto it = std::find(files_.begin(), files_.end(), fp.string());
        index_ = (it != files_.end()) ? static_cast<int>(std::distance(files_.begin(), it)) : 0;
    } catch (const fs::filesystem_error&) {
        return false;
    }

    return !files_.empty();
}

bool ImageList::next() {
    if (files_.empty()) return false;
    int last = static_cast<int>(files_.size()) - 1;
    if (index_ < last) { ++index_; return true; }
    if (index_ == last && last > 0) { index_ = 0; return true; }
    return false;
}

bool ImageList::prev() {
    if (files_.empty()) return false;
    if (index_ > 0) { --index_; return true; }
    int last = static_cast<int>(files_.size()) - 1;
    if (index_ == 0 && last > 0) { index_ = last; return true; }
    return false;
}

bool ImageList::go_first() {
    if (index_ != 0) { index_ = 0; return true; }
    return false;
}

bool ImageList::go_last() {
    if (files_.empty()) return false;
    int last = static_cast<int>(files_.size()) - 1;
    if (index_ != last) { index_ = last; return true; }
    return false;
}

bool ImageList::go_to(int idx) {
    if (idx >= 0 && idx < static_cast<int>(files_.size()) && idx != index_) {
        index_ = idx;
        return true;
    }
    return false;
}

bool ImageList::step_matching(const Filter& pred, int step) {
    if (files_.empty() || !pred) return false;
    int n = static_cast<int>(files_.size());
    if (n == 1) return false;

    // Walk at most n-1 places so we stop before landing back on the start.
    for (int i = 1; i < n; ++i) {
        int probe = ((index_ + step * i) % n + n) % n;
        if (pred(files_[probe])) {
            index_ = probe;
            return true;
        }
    }
    return false;
}

bool ImageList::next_matching(const Filter& pred) {
    return step_matching(pred, 1);
}

bool ImageList::prev_matching(const Filter& pred) {
    return step_matching(pred, -1);
}

int ImageList::count_matching(const Filter& pred) const {
    if (!pred) return static_cast<int>(files_.size());
    int n = 0;
    for (auto& f : files_) {
        if (pred(f)) ++n;
    }
    return n;
}

bool ImageList::remove_current() {
    if (files_.empty()) return false;

    files_.erase(files_.begin() + index_);
    if (files_.empty()) {
        index_ = 0;
        return false;
    }
    // Erasing shifts the successor into index_, which is already where we want
    // to be. Removing the last entry leaves index_ past the end, so wrap to the
    // start — matching the cyclic behaviour of next().
    if (index_ >= static_cast<int>(files_.size())) index_ = 0;
    return true;
}
