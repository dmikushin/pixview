#pragma once
#include <string>
#include <vector>
#include <filesystem>

class ImageList {
public:
    ImageList() = default;

    // Scan directory of the given file path, populate sorted list, set current index
    bool load(const std::string& file_path);

    const std::string& current() const { return files_[index_]; }
    int index() const { return index_; }
    int size() const { return static_cast<int>(files_.size()); }
    bool empty() const { return files_.empty(); }

    bool next();
    bool prev();
    bool go_first();
    bool go_last();
    bool go_to(int idx);

    const std::vector<std::string>& files() const { return files_; }
    const std::string& directory() const { return dir_; }

private:
    static bool is_image(const std::filesystem::path& p);

    std::vector<std::string> files_;
    std::string dir_;
    int index_ = 0;
};
