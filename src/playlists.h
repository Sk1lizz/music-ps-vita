#pragma once

#include <string>
#include <vector>

struct Playlist {
    std::string id;               // storage file name (no extension)
    std::string name;
    std::string coverPath;        // copied image ("" = derive from tracks)
    std::vector<std::string> tracks; // absolute paths
};

// Playlist storage: plain text files in a directory on the memory card.
// File format: line 1 = name, line 2 = cover path (may be empty),
// remaining lines = track paths.
class PlaylistManager {
public:
    void init(const std::string& dir);

    std::vector<Playlist>& all() { return items; }
    Playlist* find(const std::string& id);

    Playlist* create(const std::string& name); // nullptr on duplicate name
    bool remove(const std::string& id);
    void rename(Playlist& p, const std::string& newName);
    // Copies the image into <dir>/covers/. Returns false on failure.
    bool setCover(Playlist& p, const std::string& imagePath);
    void addTrack(Playlist& p, const std::string& trackPath);
    bool removeTrack(Playlist& p, const std::string& trackPath);

    const std::string& dir() const { return dir_; }

private:
    std::string dir_;
    std::vector<Playlist> items;
    void load();
    void save(const Playlist& p) const;
};
