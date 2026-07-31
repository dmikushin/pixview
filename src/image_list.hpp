#pragma once
#include <functional>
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

    // Predicate deciding whether a file should be visited. ImageList stays
    // ignorant of what makes a file interesting; the caller supplies the rule.
    using Filter = std::function<bool(const std::string&)>;

    // Cyclic navigation restricted to files satisfying `pred`. Wraps around and
    // stops before revisiting the starting file, so a filter matching one or
    // zero files cannot spin forever. Returns false when no other file matches,
    // leaving the position untouched.
    bool next_matching(const Filter& pred);
    bool prev_matching(const Filter& pred);

    // Number of files satisfying `pred`. Used to show "N of M" in the UI.
    int count_matching(const Filter& pred) const;

    // Drop the current entry from the list and land on the one that follows,
    // wrapping to the first when the last entry was removed. Only touches the
    // in-memory list — deleting the file itself is the caller's business.
    // Returns false once the list is empty, so the caller can shut down instead
    // of dereferencing a current() that no longer exists.
    bool remove_current();

    const std::vector<std::string>& files() const { return files_; }
    const std::string& directory() const { return dir_; }

private:
    static bool is_image(const std::filesystem::path& p);
    // Shared body of next_matching/prev_matching; `step` is +1 or -1.
    bool step_matching(const Filter& pred, int step);

    std::vector<std::string> files_;
    std::string dir_;
    int index_ = 0;
};
