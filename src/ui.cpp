#include "ui.h"

#include <SDL2/SDL_image.h>

#include <dirent.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

// ---------------------------------------------------------------- colors

const SDL_Color UI_BG = {18, 19, 22, 255};
const SDL_Color UI_PANEL = {28, 29, 34, 255};
const SDL_Color UI_SEL = {42, 44, 52, 255};
const SDL_Color UI_ACCENT = {250, 45, 72, 255};
const SDL_Color UI_TEXT = {245, 245, 247, 255};
const SDL_Color UI_DIM = {152, 152, 157, 255};
const SDL_Color UI_TRACK = {58, 58, 64, 255};

// ------------------------------------------------------------------ text

SDL_Texture* uiMakeText(SDL_Renderer* ren, TTF_Font* f, const std::string& s,
                        SDL_Color c) {
    SDL_Surface* surf = TTF_RenderUTF8_Blended(f, s.c_str(), c);
    if (!surf) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
    SDL_FreeSurface(surf);
    return tex;
}

int uiTextWidth(TTF_Font* f, const std::string& s) {
    int w = 0;
    TTF_SizeUTF8(f, s.c_str(), &w, nullptr);
    return w > 0 ? w : 0;
}

std::string uiTruncate(TTF_Font* f, const std::string& s, int maxW) {
    if (uiTextWidth(f, s) <= maxW) return s;
    std::string t = s;
    while (t.size() > 1) {
        t.pop_back();
        if (uiTextWidth(f, t + "…") <= maxW) return t + "…";
    }
    return "…";
}

void uiDrawText(SDL_Renderer* ren, TTF_Font* f, const std::string& s,
                int x, int y, SDL_Color c) {
    SDL_Texture* t = uiMakeText(ren, f, s, c);
    if (!t) return;
    int w, h;
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderCopy(ren, t, nullptr, &r);
    SDL_DestroyTexture(t);
}

void uiDrawTextCentered(SDL_Renderer* ren, TTF_Font* f, const std::string& s,
                        int cx, int cy, SDL_Color c) {
    SDL_Texture* t = uiMakeText(ren, f, s, c);
    if (!t) return;
    int w, h;
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_Rect r = {cx - w / 2, cy - h / 2, w, h};
    SDL_RenderCopy(ren, t, nullptr, &r);
    SDL_DestroyTexture(t);
}

std::string uiFmtTime(double sec) {
    int s = (int)sec;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}

// ------------------------------------------------------------ text cache

SDL_Texture* TextRowCache::find(int index, bool selected) const {
    for (int i = 0; i < N; ++i)
        if (slots[i].tex && slots[i].index == index && slots[i].selected == selected)
            return slots[i].tex;
    return nullptr;
}

void TextRowCache::insert(int index, bool selected, SDL_Texture* tex) {
    int s = next;
    next = (next + 1) % N;
    if (slots[s].tex) SDL_DestroyTexture(slots[s].tex);
    slots[s].index = index;
    slots[s].selected = selected;
    slots[s].tex = tex;
}

void TextRowCache::clear() {
    for (int i = 0; i < N; ++i) {
        if (slots[i].tex) {
            SDL_DestroyTexture(slots[i].tex);
            slots[i].tex = nullptr;
            slots[i].index = -1;
        }
    }
}

// ------------------------------------------------------------ thumb cache

void ThumbCache::init(SDL_Renderer* r) {
    ren = r;
}

void ThumbCache::clear() {
    for (int i = 0; i < N; ++i) {
        if (slots[i].tex) {
            SDL_DestroyTexture(slots[i].tex);
            slots[i].tex = nullptr;
            slots[i].path.clear();
        }
    }
}

SDL_Texture* ThumbCache::get(const std::string& path, int w, int h) {
    if (path.empty() || !ren) return nullptr;
    for (int i = 0; i < N; ++i)
        if (slots[i].tex && slots[i].path == path && slots[i].w == w && slots[i].h == h)
            return slots[i].tex;

    SDL_Texture* src = IMG_LoadTexture(ren, path.c_str());
    if (!src) return nullptr;

    SDL_Texture* dst = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_TARGET, w, h);
    SDL_Texture* result;
    if (dst) {
        SDL_SetTextureBlendMode(dst, SDL_BLENDMODE_BLEND);
        SDL_SetRenderTarget(ren, dst);
        int cw, ch;
        SDL_QueryTexture(src, nullptr, nullptr, &cw, &ch);
        if (cw > 0 && ch > 0) {
            double s = std::min((double)w / cw, (double)h / ch);
            int dw = (int)(cw * s), dh = (int)(ch * s);
            SDL_Rect dr = {(w - dw) / 2, (h - dh) / 2, dw, dh};
            SDL_RenderCopy(ren, src, nullptr, &dr);
        }
        SDL_SetRenderTarget(ren, nullptr);
        SDL_DestroyTexture(src);
        result = dst;
    } else {
        // Render targets may be unsupported (some Vita SDL builds): cache
        // the raw texture — drawCoverFit scales it at draw time.
        result = src;
    }

    int s = next;
    next = (next + 1) % N;
    if (slots[s].tex) SDL_DestroyTexture(slots[s].tex);
    slots[s].path = path;
    slots[s].w = w;
    slots[s].h = h;
    slots[s].tex = result;
    return result;
}

// -------------------------------------------------------------- geometry

bool uiInRect(int x, int y, const SDL_Rect& r) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

// -------------------------------------------------------------- controls

void uiDrawButton(SDL_Renderer* ren, const UiFonts& f, const SDL_Rect& r,
                  const std::string& label, SDL_Color text, bool focused) {
    if (focused) {
        SDL_SetRenderDrawColor(ren, 52, 54, 66, 255);
        SDL_RenderFillRect(ren, &r);
        SDL_SetRenderDrawColor(ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
        SDL_RenderDrawRect(ren, &r);
    } else {
        SDL_SetRenderDrawColor(ren, UI_PANEL.r, UI_PANEL.g, UI_PANEL.b, 255);
        SDL_RenderFillRect(ren, &r);
    }
    uiDrawTextCentered(ren, f.small, label, r.x + r.w / 2, r.y + r.h / 2, text);
}

// ----------------------------------------------------------------- files

bool uiFileExists(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (f) {
        std::fclose(f);
        return true;
    }
    return false;
}

std::string uiFindCoverFile(const std::string& audioPath) {
    // Listing-based lookup: probing candidate names one by one is slow in
    // emulators (each stat on a missing file can take hundreds of ms).
    static const char* coverNames[] = {"cover.jpg", "cover.png", "cover.jpeg",
                                       "folder.jpg", "front.jpg", "front.png"};

    size_t slash = audioPath.find_last_of('/');
    std::string dir = slash == std::string::npos ? "." : audioPath.substr(0, slash);
    std::string base = audioPath.substr(slash == std::string::npos ? 0 : slash + 1);
    size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    std::transform(base.begin(), base.end(), base.begin(), ::tolower);

    DIR* d = opendir(dir.c_str());
    if (!d) return "";
    std::string result;
    struct dirent* de;
    while ((de = readdir(d)) != nullptr) {
        std::string n = de->d_name;
        std::string lowerName = n;
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::tolower);
        bool isCover = false;
        for (const char* c : coverNames)
            if (lowerName == c) {
                isCover = true;
                break;
            }
        if (!isCover) {
            size_t nd = lowerName.find_last_of('.');
            std::string nb = nd == std::string::npos ? lowerName : lowerName.substr(0, nd);
            isCover = (nb == base) &&
                      (lowerName.size() > 4 &&
                       (lowerName.compare(lowerName.size() - 4, 4, ".jpg") == 0 ||
                        lowerName.compare(lowerName.size() - 4, 4, ".png") == 0 ||
                        lowerName.compare(lowerName.size() - 5, 5, ".jpeg") == 0));
        }
        if (isCover) {
            result = dir + "/" + n;
            break;
        }
    }
    closedir(d);
    return result;
}

bool uiCopyFile(const std::string& from, const std::string& to) {
    FILE* in = std::fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE* out = std::fopen(to.c_str(), "wb");
    if (!out) {
        std::fclose(in);
        return false;
    }
    char buf[64 * 1024];
    size_t n;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof buf, in)) > 0) {
        if (std::fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    std::fclose(in);
    std::fclose(out);
    if (!ok) std::remove(to.c_str());
    return ok;
}
