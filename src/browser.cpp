#include "browser.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <cstring>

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

bool isAudio(const std::string& name) {
    std::string n = lower(name);
    return endsWith(n, ".mp3") || endsWith(n, ".ogg") ||
           endsWith(n, ".flac") || endsWith(n, ".wav") ||
           endsWith(n, ".m3u") || endsWith(n, ".m3u8");
}

bool isDir(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISDIR(st.st_mode);
}

} // namespace

void Browser::setDir(const std::string& dir) {
    cwd = dir;
    while (!cwd.empty() && cwd.back() == '/') cwd.pop_back();
    if (cwd.empty()) cwd = "/";
    refresh();
}

void Browser::refresh() {
    items.clear();
    DIR* d = opendir(cwd.c_str());
    if (!d) {
        sel = 0;
        return;
    }
    std::vector<Entry> dirs, files;
    struct dirent* de;
    while ((de = readdir(d)) != nullptr) {
        std::string name = de->d_name;
        if (name == "." || name == "..") continue;
        std::string full = cwd + "/" + name;
        if (isDir(full)) dirs.push_back({name, full, true});
        else if (isAudio(name)) files.push_back({name, full, false});
    }
    closedir(d);

    auto byName = [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); };
    std::sort(dirs.begin(), dirs.end(), byName);
    std::sort(files.begin(), files.end(), byName);

    if (cwd != "/") {
        size_t slash = cwd.find_last_of('/');
        if (slash != std::string::npos) {
            std::string parent = cwd.substr(0, slash);
            if (parent.empty()) parent = "/";
            items.push_back({"..", parent, true});
        }
    }
    items.insert(items.end(), dirs.begin(), dirs.end());
    items.insert(items.end(), files.begin(), files.end());
    sel = 0;
}

void Browser::setIndex(int i) {
    if (items.empty()) { sel = 0; return; }
    sel = std::max(0, std::min(i, (int)items.size() - 1));
}

void Browser::move(int delta) {
    if (items.empty()) { sel = 0; return; }
    sel += delta;
    if (sel < 0) sel = 0;
    if (sel >= (int)items.size()) sel = (int)items.size() - 1;
}

const Entry* Browser::selected() const {
    if (sel < 0 || sel >= (int)items.size()) return nullptr;
    return &items[sel];
}

bool Browser::enterSelectedDir() {
    const Entry* e = selected();
    if (!e || !e->isDir) return false;
    setDir(e->path);
    return true;
}

bool Browser::goUp() {
    if (cwd == "/") return false;
    size_t slash = cwd.find_last_of('/');
    if (slash == std::string::npos) return false;
    std::string parent = cwd.substr(0, slash);
    if (parent.empty()) parent = "/";
    setDir(parent);
    return true;
}
