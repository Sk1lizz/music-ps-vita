#include "playlists.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "ui.h"

namespace {

std::string joinPath(const std::string& dir, const std::string& name) {
    return dir + "/" + name;
}

void readLines(const std::string& path, std::vector<std::string>& out) {
    out.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    char line[2048];
    while (std::fgets(line, sizeof line, f)) {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        out.push_back(s);
    }
    std::fclose(f);
}

} // namespace

void PlaylistManager::init(const std::string& dir) {
    dir_ = dir;
    load();
}

void PlaylistManager::load() {
    items.clear();
    DIR* d = opendir(dir_.c_str());
    if (!d) return;
    struct dirent* de;
    while ((de = readdir(d)) != nullptr) {
        std::string name = de->d_name;
        if (name.size() < 5 || name.compare(name.size() - 4, 4, ".txt") != 0)
            continue;
        std::vector<std::string> lines;
        readLines(joinPath(dir_, name), lines);
        Playlist p;
        p.id = name.substr(0, name.size() - 4);
        if (!lines.empty()) p.name = lines[0];
        if (p.name.empty()) p.name = p.id;
        if (lines.size() > 1) p.coverPath = lines[1];
        for (size_t i = 2; i < lines.size(); ++i)
            if (!lines[i].empty()) p.tracks.push_back(lines[i]);
        items.push_back(p);
    }
    closedir(d);
}

void PlaylistManager::save(const Playlist& p) const {
    std::string path = joinPath(dir_, p.id + ".txt");
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::string name = p.name;
    // the file format is line-based: strip newlines
    std::replace(name.begin(), name.end(), '\n', ' ');
    std::replace(name.begin(), name.end(), '\r', ' ');
    std::fprintf(f, "%s\n%s\n", name.c_str(), p.coverPath.c_str());
    for (const std::string& t : p.tracks) std::fprintf(f, "%s\n", t.c_str());
    std::fclose(f);
}

Playlist* PlaylistManager::find(const std::string& id) {
    for (Playlist& p : items)
        if (p.id == id) return &p;
    return nullptr;
}

Playlist* PlaylistManager::create(const std::string& name) {
    std::string nm = name;
    std::replace(nm.begin(), nm.end(), '\n', ' ');
    if (nm.empty()) return nullptr;
    for (const Playlist& p : items)
        if (p.name == nm) return nullptr; // duplicate
    Playlist p;
    p.name = nm;
    p.id = "pl_" + std::to_string((unsigned long long)time(nullptr));
    items.push_back(p);
    save(p);
    return &items.back();
}

bool PlaylistManager::remove(const std::string& id) {
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].id == id) {
            std::remove(joinPath(dir_, id + ".txt").c_str());
            items.erase(items.begin() + i);
            return true;
        }
    }
    return false;
}

void PlaylistManager::rename(Playlist& p, const std::string& newName) {
    std::string nm = newName;
    std::replace(nm.begin(), nm.end(), '\n', ' ');
    if (nm.empty() || nm == p.name) return;
    for (const Playlist& q : items)
        if (q.id != p.id && q.name == nm) return; // duplicate
    p.name = nm;
    save(p);
}

bool PlaylistManager::setCover(Playlist& p, const std::string& imagePath) {
    std::string ext = imagePath.substr(imagePath.find_last_of('.'));
    std::string dst = dir_ + "/covers/pl_" + p.id + ext;
    mkdir((dir_ + "/covers").c_str(), 0777);
    if (!uiCopyFile(imagePath, dst)) return false;
    // remove the old cover file if it differs
    if (!p.coverPath.empty() && p.coverPath != dst) std::remove(p.coverPath.c_str());
    p.coverPath = dst;
    save(p);
    return true;
}

void PlaylistManager::addTrack(Playlist& p, const std::string& trackPath) {
    if (std::find(p.tracks.begin(), p.tracks.end(), trackPath) != p.tracks.end())
        return; // already present
    p.tracks.push_back(trackPath);
    save(p);
}

bool PlaylistManager::removeTrack(Playlist& p, const std::string& trackPath) {
    auto it = std::find(p.tracks.begin(), p.tracks.end(), trackPath);
    if (it == p.tracks.end()) return false;
    p.tracks.erase(it);
    save(p);
    return true;
}
