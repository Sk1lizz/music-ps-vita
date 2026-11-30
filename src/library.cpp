#include "library.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>

#include "tags.h"
#include "ui.h"

namespace {

std::string lower(const std::string& s) {
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return r;
}

bool endsWith(const std::string& s, const char* suf) {
    size_t l = std::strlen(suf);
    return s.size() >= l && s.compare(s.size() - l, l, suf) == 0;
}

bool isMp3(const std::string& name) {
    return endsWith(lower(name), ".mp3");
}

bool isDir(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// Saves embedded cover bytes to coverCacheDir. Detects JPEG/PNG by signature.
std::string saveEmbeddedCover(const std::string& dir, int albumIdx,
                              const std::vector<unsigned char>& data) {
    if (data.size() < 8) return "";
    std::string ext;
    if (data[0] == 0xFF && data[1] == 0xD8) ext = ".jpg";
    else if (data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G')
        ext = ".png";
    else
        return "";
    std::string path = dir + "/alb_" + std::to_string(albumIdx) + ext;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return "";
    std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    return path;
}

} // namespace

int Library::scan(const std::vector<std::string>& rootDirs,
                  const std::string& coverCacheDir,
                  std::function<void(int, int)> progress) {
    tracks.clear();
    albums.clear();
    artists.clear();

    std::map<std::string, int> artistIdx; // lowercased name -> index
    std::map<int, std::map<std::string, int>> albumIdx; // artist -> album -> index

    int filesSeen = 0;

    // recursive walk (iterative with a stack to keep it simple)
    std::vector<std::string> dirs(rootDirs);
    while (!dirs.empty()) {
        std::string dir = dirs.back();
        dirs.pop_back();
        DIR* d = opendir(dir.c_str());
        if (!d) continue;

        std::vector<std::string> subdirs;
        std::vector<std::string> files;
        struct dirent* de;
        while ((de = readdir(d)) != nullptr) {
            std::string name = de->d_name;
            if (name.empty() || name[0] == '.') continue;
            std::string full = dir + "/" + name;
            if (isDir(full)) subdirs.push_back(full);
            else if (isMp3(name)) files.push_back(full);
        }
        closedir(d);

        for (const std::string& f : files) {
            ++filesSeen;

            TrackMeta meta = readTrackMeta(f);
            LibraryTrack t;
            t.path = f;
            t.title = meta.title.empty() ? baseNameNoExt(f) : meta.title;
            t.artist = meta.artist.empty() ? "Неизвестный исполнитель" : meta.artist;
            t.album = meta.album.empty() ? "Неизвестный альбом" : meta.album;
            t.genre = meta.genre;
            t.trackNo = meta.trackNo;

            int trackId = (int)tracks.size();
            tracks.push_back(t);

            // artist
            std::string akey = lower(t.artist);
            int aid;
            auto ai = artistIdx.find(akey);
            if (ai == artistIdx.end()) {
                LibraryArtist a;
                a.name = t.artist;
                aid = (int)artists.size();
                artists.push_back(a);
                artistIdx[akey] = aid;
            } else {
                aid = ai->second;
            }

            // album
            std::string alkey = lower(t.album);
            int alb;
            auto& map = albumIdx[aid];
            auto mi = map.find(alkey);
            if (mi == map.end()) {
                LibraryAlbum al;
                al.artist = t.artist;
                al.name = t.album;
                alb = (int)albums.size();
                albums.push_back(al);
                map[alkey] = alb;

                // album cover: nearby file first, embedded APIC second
                std::string cf = uiFindCoverFile(f);
                if (!cf.empty()) albums[alb].coverPath = cf;
                else if (meta.hasCover())
                    albums[alb].coverPath = saveEmbeddedCover(coverCacheDir, alb, meta.cover);
            } else {
                alb = mi->second;
            }
            albums[alb].tracks.push_back(trackId);

            if (progress && (filesSeen % 8) == 0)
                progress(filesSeen, (int)tracks.size());
        }

        dirs.insert(dirs.end(), subdirs.begin(), subdirs.end());
        if (dirs.size() > 200) break; // sanity cap
    }

    // sort
    std::sort(artists.begin(), artists.end(),
              [](const LibraryArtist& a, const LibraryArtist& b) {
                  return lower(a.name) < lower(b.name);
              });

    // Albums keep their artist *name*; rebuild artist.albums by name matching.
    for (auto& ar : artists) ar.albums.clear();
    for (size_t i = 0; i < albums.size(); ++i) {
        for (size_t j = 0; j < artists.size(); ++j) {
            if (lower(albums[i].artist) == lower(artists[j].name)) {
                artists[j].albums.push_back((int)i);
                break;
            }
        }
        // sort album tracks: trackNo (when present), then title
        auto& trs = albums[i].tracks;
        std::sort(trs.begin(), trs.end(), [&](int a, int b) {
            const LibraryTrack& ta = tracks[a];
            const LibraryTrack& tb = tracks[b];
            int na = ta.trackNo > 0 ? ta.trackNo : 100000;
            int nb = tb.trackNo > 0 ? tb.trackNo : 100000;
            if (na != nb) return na < nb;
            return lower(ta.title) < lower(tb.title);
        });
    }
    for (auto& ar : artists) {
        std::sort(ar.albums.begin(), ar.albums.end(), [&](int a, int b) {
            return lower(albums[a].name) < lower(albums[b].name);
        });
    }

    if (progress) progress(filesSeen, (int)tracks.size());
    return (int)tracks.size();
}

const LibraryTrack* Library::findByPath(const std::string& path) const {
    for (const LibraryTrack& t : tracks)
        if (t.path == path) return &t;
    return nullptr;
}

int Library::albumForTrack(int trackId) const {
    for (size_t i = 0; i < albums.size(); ++i)
        for (int t : albums[i].tracks)
            if (t == trackId) return (int)i;
    return -1;
}

std::vector<std::string> Library::allTracksInOrder() const {
    std::vector<std::string> out;
    out.reserve(tracks.size());
    for (const LibraryArtist& ar : artists)
        for (int al : ar.albums)
            for (int t : albums[al].tracks)
                out.push_back(tracks[t].path);
    return out;
}
