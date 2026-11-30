#pragma once

#include <functional>
#include <string>
#include <vector>

struct LibraryTrack {
    std::string path;
    std::string title;
    std::string artist;
    std::string album;
    std::string genre;
    int trackNo = 0;

    LibraryTrack() = default;
    LibraryTrack(std::string p, std::string t, std::string ar, std::string al,
                 std::string g, int n)
        : path(std::move(p)), title(std::move(t)), artist(std::move(ar)),
          album(std::move(al)), genre(std::move(g)), trackNo(n) {}
};

struct LibraryAlbum {
    std::string artist;      // normalized artist name
    std::string name;
    std::string coverPath;   // absolute path to cached cover ("" = none)
    std::vector<int> tracks; // indices into Library::tracks
};

struct LibraryArtist {
    std::string name;
    std::vector<int> albums; // indices into Library::albums
};

// In-memory media library, built by scanning the memory card.
class Library {
public:
    std::vector<LibraryTrack> tracks;
    std::vector<LibraryAlbum> albums;
    std::vector<LibraryArtist> artists;

    // Recursively scans the root dirs for MP3s, reads tags, groups into
    // artists/albums and caches album covers into coverCacheDir.
    // progress(files, tracks) is called periodically.
    // Returns the number of tracks found.
    int scan(const std::vector<std::string>& rootDirs, const std::string& coverCacheDir,
             std::function<void(int, int)> progress);

    const LibraryTrack* findByPath(const std::string& path) const;
    // Album containing the given track index, or -1.
    int albumForTrack(int trackId) const;
    // Sorted flat list of all track paths (artist → album → track order).
    std::vector<std::string> allTracksInOrder() const;
};
