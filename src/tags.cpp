#include "tags.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

bool readRange(const std::string& path, long offset, std::vector<unsigned char>& out, size_t maxBytes) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, offset, SEEK_SET);
    out.resize(maxBytes);
    size_t got = std::fread(out.data(), 1, maxBytes, f);
    std::fclose(f);
    out.resize(got);
    return got > 0;
}

size_t fileSize(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return 0;
    std::fseek(f, 0, SEEK_END);
    long sz = std::ftell(f);
    std::fclose(f);
    return sz > 0 ? (size_t)sz : 0;
}

// ---------------------------------------------------------------- encodings

std::string utf8FromLatin1(const unsigned char* p, size_t n) {
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        unsigned c = p[i];
        if (c < 0x80) out += (char)c;
        else {
            out += (char)(0xC0 | (c >> 6));
            out += (char)(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// Windows-1251 -> UTF-8. Used when 0x80..0x9F bytes are present, which is
// a strong hint of cp1251 in Russian-language MP3 tags.
std::string utf8FromCp1251(const unsigned char* p, size_t n) {
    static const unsigned short table[128] = {
        0x0402,0x0403,0x201A,0x0453,0x201E,0x2026,0x2020,0x2021,0x20AC,0x2030,0x0409,0x2039,0x040A,0x040C,0x040B,0x040F,
        0x0452,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x0098,0x2122,0x0459,0x203A,0x045A,0x045C,0x045B,0x045F,
        0x00A0,0x040E,0x045E,0x0408,0x00A4,0x0490,0x00A6,0x00A7,0x0401,0x00A9,0x0404,0x00AB,0x00AC,0x00AD,0x00AE,0x0407,
        0x00B0,0x00B1,0x0406,0x0456,0x0491,0x00B5,0x00B6,0x00B7,0x0451,0x2116,0x0454,0x00BB,0x0458,0x0405,0x0455,0x0457,
        0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,0x041F,
        0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,0x0428,0x0429,0x042A,0x042B,0x042C,0x042D,0x042E,0x042F,
        0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,0x043F,
        0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,0x0448,0x0449,0x044A,0x044B,0x044C,0x044D,0x044E,0x044F
    };
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        unsigned c = p[i];
        if (c < 0x80) { out += (char)c; continue; }
        unsigned cp = table[c - 0x80];
        if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

bool looksCp1251(const unsigned char* p, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (p[i] >= 0x80 && p[i] <= 0x9F) return true;
    return false;
}

// UTF-16 (with or without BOM) -> UTF-8
std::string utf8FromUtf16(const unsigned char* p, size_t n) {
    bool le = true;
    size_t off = 0;
    if (n >= 2) {
        if (p[0] == 0xFF && p[1] == 0xFE) { le = true; off = 2; }
        else if (p[0] == 0xFE && p[1] == 0xFF) { le = false; off = 2; }
    }
    std::string out;
    for (size_t i = off; i + 1 < n; i += 2) {
        unsigned u = le ? (p[i] | (p[i + 1] << 8)) : ((p[i] << 8) | p[i + 1]);
        if (u == 0) break;
        if (u < 0x80) out += (char)u;
        else if (u < 0x800) {
            out += (char)(0xC0 | (u >> 6));
            out += (char)(0x80 | (u & 0x3F));
        } else {
            out += (char)(0xE0 | (u >> 12));
            out += (char)(0x80 | ((u >> 6) & 0x3F));
            out += (char)(0x80 | (u & 0x3F));
        }
    }
    return out;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == 0)) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == 0)) --b;
    return s.substr(a, b - a);
}

std::string decodeText(const unsigned char* p, size_t n) {
    if (n == 0) return "";
    switch (p[0]) {
        case 0: // latin1 (usually cp1251 for Russian tags)
            if (looksCp1251(p + 1, n - 1)) return utf8FromCp1251(p + 1, n - 1);
            return utf8FromLatin1(p + 1, n - 1);
        case 1: // UTF-16 with BOM
            return utf8FromUtf16(p + 1, n - 1);
        case 2: { // UTF-16BE without BOM
            std::vector<unsigned char> tmp;
            tmp.reserve(n + 1);
            tmp.push_back(0xFE);
            tmp.push_back(0xFF);
            tmp.insert(tmp.end(), p + 1, p + n);
            return utf8FromUtf16(tmp.data(), tmp.size());
        }
        case 3: // UTF-8
            return std::string(reinterpret_cast<const char*>(p + 1), n - 1);
        default:
            return utf8FromLatin1(p + 1, n - 1);
    }
}

// -------------------------------------------------------------- ID3 genres

static const char* genreTable[] = {
    "Blues","Classic Rock","Country","Dance","Disco","Funk","Grunge",
    "Hip-Hop","Jazz","Metal","New Age","Oldies","Other","Pop","R&B","Rap",
    "Reggae","Rock","Techno","Industrial","Alternative","Ska","Death Metal",
    "Pranks","Soundtrack","Euro-Techno","Ambient","Trip-Hop","Vocal",
    "Jazz+Funk","Fusion","Trance","Classical","Instrumental","Acid","House",
    "Game","Sound Clip","Gospel","Noise","Alt Rock","Bass","Soul","Punk",
    "Space","Meditative","Instrumental Pop","Instrumental Rock","Ethnic",
    "Gothic","Darkwave","Techno-Industrial","Electronic","Pop-Folk",
    "Eurodance","Dream","Southern Rock","Comedy","Cult","Gangsta Rap",
    "Top 40","Christian Rap","Pop/Funk","Jungle","Native American","Cabaret",
    "New Wave","Psychedelic","Rave","Showtunes","Trailer","Lo-Fi","Tribal",
    "Acid Punk","Acid Jazz","Polka","Retro","Musical","Rock & Roll",
    "Hard Rock","Folk","Folk-Rock","National Folk","Swing","Fast-Fusion",
    "Bebop","Latin","Revival","Celtic","Bluegrass","Avantgarde","Gothic Rock",
    "Progressive Rock","Psychedelic Rock","Symphonic Rock","Slow Rock",
    "Big Band","Chorus","Easy Listening","Acoustic","Humour","Speech",
    "Chanson","Opera","Chamber Music","Sonata","Symphony","Booty Bass",
    "Primus","Porn Groove","Satire","Slow Jam","Club","Tango","Samba",
    "Folklore","Ballad","Power Ballad","Rhythmic Soul","Freestyle","Duet",
    "Punk Rock","Drum Solo","A Cappella","Euro-House","Dance Hall","Goa",
    "Drum & Bass","Club-House","Hardcore","Terror","Indie","BritPop",
    "Negerpunk","Polsk Punk","Beat","Christian Gangsta Rap","Heavy Metal",
    "Black Metal","Crossover","Contemporary Christian","Christian Rock",
    "Merengue","Salsa","Thrash Metal","Anime","JPop","Synthpop"
};

static std::string parseGenre(const std::string& raw) {
    std::string s = trim(raw);
    if (s.empty()) return "";
    if (s[0] == '(') {
        size_t close = s.find(')');
        if (close != std::string::npos) {
            int n = atoi(s.substr(1, close - 1).c_str());
            std::string rest = trim(s.substr(close + 1));
            if (n >= 0 && n < 148) return genreTable[n];
            if (!rest.empty()) return rest;
            return "";
        }
    }
    // pure number?
    bool digits = !s.empty();
    for (char c : s) if (c < '0' || c > '9') { digits = false; break; }
    if (digits) {
        int n = atoi(s.c_str());
        if (n >= 0 && n < 148) return genreTable[n];
    }
    return s;
}

static int parseTrackNo(const std::string& raw) {
    int n = atoi(trim(raw).c_str());
    return n > 0 ? n : 0;
}

// -------------------------------------------------------------------- ID3v2

bool parseId3v2(const std::string& path, TrackMeta& meta) {
    std::vector<unsigned char> head;
    if (!readRange(path, 0, head, 10) || head.size() < 10) return false;
    if (std::memcmp(head.data(), "ID3", 3) != 0) return false;

    unsigned ver = head[3];
    if (ver < 3 || ver > 4) return false;
    unsigned flags = head[5];
    if (flags & 0x80) return false; // unsynchronisation is rare — skip it

    size_t tagSize = ((size_t)head[6] << 21) | ((size_t)head[7] << 14) |
                     ((size_t)head[8] << 7) | head[9];
    std::vector<unsigned char> tag;
    if (!readRange(path, 10, tag, tagSize)) return false;

    size_t pos = 0;
    if ((flags & 0x40) && ver == 4) { // extended header
        if (pos + 4 > tag.size()) return false;
        size_t esz = ((size_t)tag[pos] << 21) | ((size_t)tag[pos + 1] << 14) |
                     ((size_t)tag[pos + 2] << 7) | tag[pos + 3];
        pos += esz;
    }

    while (pos + 10 <= tag.size()) {
        if (tag[pos] == 0) break; // padding
        char id[5] = {(char)tag[pos], (char)tag[pos + 1], (char)tag[pos + 2],
                      (char)tag[pos + 3], 0};
        size_t fsize;
        if (ver == 4)
            fsize = ((size_t)tag[pos + 4] << 21) | ((size_t)tag[pos + 5] << 14) |
                    ((size_t)tag[pos + 6] << 7) | tag[pos + 7];
        else
            fsize = ((size_t)tag[pos + 4] << 24) | ((size_t)tag[pos + 5] << 16) |
                    ((size_t)tag[pos + 6] << 8) | tag[pos + 7];
        size_t dataOff = pos + 10;
        if (dataOff + fsize > tag.size()) break;

        if (std::strcmp(id, "TIT2") == 0 && meta.title.empty())
            meta.title = trim(decodeText(tag.data() + dataOff, fsize));
        else if (std::strcmp(id, "TPE1") == 0 && meta.artist.empty())
            meta.artist = trim(decodeText(tag.data() + dataOff, fsize));
        else if (std::strcmp(id, "TALB") == 0 && meta.album.empty())
            meta.album = trim(decodeText(tag.data() + dataOff, fsize));
        else if (std::strcmp(id, "TCON") == 0 && meta.genre.empty())
            meta.genre = parseGenre(decodeText(tag.data() + dataOff, fsize));
        else if (std::strcmp(id, "TRCK") == 0 && meta.trackNo == 0)
            meta.trackNo = parseTrackNo(decodeText(tag.data() + dataOff, fsize));
        else if (std::strcmp(id, "APIC") == 0 && meta.cover.empty()) {
            const unsigned char* d = tag.data() + dataOff;
            size_t n = fsize;
            size_t i = 1; // skip encoding byte
            if (i < n) {
                while (i < n && d[i] != 0) ++i; // mime type
                ++i;
                if (i < n) {
                    ++i; // picture type
                    unsigned enc = d[0];
                    if (enc == 1 || enc == 2) { // UTF-16 description
                        while (i + 1 < n && !(d[i] == 0 && d[i + 1] == 0)) i += 2;
                        i += 2;
                    } else {
                        while (i < n && d[i] != 0) ++i;
                        ++i;
                    }
                    if (i < n) meta.cover.assign(d + i, d + n);
                }
            }
        }
        pos = dataOff + fsize;
    }
    return !meta.title.empty() || !meta.artist.empty() || meta.hasCover();
}

// -------------------------------------------------------------------- ID3v1

void parseId3v1(const std::string& path, TrackMeta& meta) {
    size_t sz = fileSize(path);
    if (sz < 128) return;
    std::vector<unsigned char> tail;
    if (!readRange(path, (long)(sz - 128), tail, 128) || tail.size() < 128) return;
    if (std::memcmp(tail.data(), "TAG", 3) != 0) return;

    auto readField = [&tail](size_t off, size_t len) {
        const unsigned char* p = tail.data() + off;
        size_t n = 0;
        while (n < len && p[n] != 0) ++n;
        if (looksCp1251(p, n)) return utf8FromCp1251(p, n);
        return utf8FromLatin1(p, n);
    };
    if (meta.title.empty()) meta.title = trim(readField(3, 30));
    if (meta.artist.empty()) meta.artist = trim(readField(33, 30));
    if (meta.album.empty()) meta.album = trim(readField(63, 30));
    if (meta.genre.empty()) {
        unsigned g = tail[127];
        if (g < 148) meta.genre = genreTable[g];
    }
}

// --------------------------------------------------------- Vorbis comments

void parseVorbisComments(const std::string& path, TrackMeta& meta) {
    std::vector<unsigned char> buf;
    if (!readRange(path, 0, buf, 256 * 1024)) return;

    auto scan = [&buf](const char* key, std::string& target) {
        if (!target.empty()) return;
        size_t klen = std::strlen(key);
        for (size_t i = 0; i + klen < buf.size(); ++i) {
            if (std::memcmp(buf.data() + i, key, klen) == 0) {
                size_t j = i + klen;
                while (j < buf.size() && buf[j] >= 0x20) ++j;
                target = std::string(reinterpret_cast<const char*>(buf.data() + i + klen),
                                     j - (i + klen));
                break;
            }
        }
    };
    scan("TITLE=", meta.title);
    scan("ARTIST=", meta.artist);
    scan("ALBUM=", meta.album);
    scan("GENRE=", meta.genre);
    if (meta.trackNo == 0) {
        std::string tn;
        scan("TRACKNUMBER=", tn);
        meta.trackNo = parseTrackNo(tn);
    }
}

} // namespace

TrackMeta readTrackMeta(const std::string& path) {
    TrackMeta meta;
    parseId3v2(path, meta);
    parseId3v1(path, meta);
    // Vorbis comments only exist in OGG/FLAC — the 256 KiB probe is wasted
    // on MP3s and slows scanning on slow storage.
    std::string ext = path.substr(path.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (ext == "ogg" || ext == "flac") parseVorbisComments(path, meta);
    if (meta.title.empty()) meta.title = baseNameNoExt(path);
    return meta;
}

std::string baseNameNoExt(const std::string& path) {
    std::string name = path;
    size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name = name.substr(0, dot);

    // Strip a leading track number like "01 - ", "01.", "01 "
    size_t i = 0;
    while (i < name.size() && name[i] >= '0' && name[i] <= '9') ++i;
    if (i > 0 && i <= 3) {
        size_t j = i;
        while (j < name.size() && (name[j] == ' ' || name[j] == '.' ||
                                   name[j] == '-' || name[j] == '_'))
            ++j;
        if (j > i) name = name.substr(j);
    }
    return name;
}
