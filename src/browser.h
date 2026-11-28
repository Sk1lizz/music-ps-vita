#pragma once

#include <string>
#include <vector>

struct Entry {
    std::string name;   // display name
    std::string path;   // full path
    bool isDir = false;

    Entry() = default;
    Entry(std::string n, std::string p, bool d)
        : name(std::move(n)), path(std::move(p)), isDir(d) {}
};

// Filesystem browser: lists directories and supported audio files.
class Browser {
public:
    void setDir(const std::string& dir);
    void refresh();

    const std::string& dir() const { return cwd; }
    const std::vector<Entry>& entries() const { return items; }
    int index() const { return sel; }

    void setIndex(int i);
    void move(int delta);

    // Selected entry or nullptr when the list is empty.
    const Entry* selected() const;

    // Enter the selected directory. Returns true when the dir changed.
    bool enterSelectedDir();
    // Go to the parent directory. Returns true when the dir changed.
    bool goUp();

private:
    std::string cwd;
    std::vector<Entry> items;
    int sel = 0;
};
