#pragma once

#include <string>
#include <vector>

// Metadata read from audio files. Strings are UTF-8.
struct TrackMeta {
    std::string title;
    std::string artist;
    std::string album;
    std::string genre;
    int trackNo = 0; // 0 = unknown
    std::vector<unsigned char> cover; // embedded picture (JPEG/PNG)

    bool hasCover() const { return !cover.empty(); }
};

// Reads ID3v1/v2 (MP3) and Vorbis comments (OGG/FLAC). Falls back to
// the file name for the title. Never fails — returns empty strings at worst.
TrackMeta readTrackMeta(const std::string& path);

// "01 - Artist - Song.mp3" -> "Artist - Song"
std::string baseNameNoExt(const std::string& path);
