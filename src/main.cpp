// Vita Music — audio player for PS Vita (homebrew).
// SDL2 UI + SoLoud audio (Vita) / SDL2_mixer (desktop testing).

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include "browser.h"
#include "player.h"
#include "tags.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// --------------------------------------------------------------- constants

static const int W = 960, H = 544;
static const int LIST_TOP = 64;
static const int BAR_TOP = 460;   // now-playing bar
static const int ROW_H = 32;

static const SDL_Color BG = {22, 24, 30, 255};
static const SDL_Color PANEL = {16, 18, 22, 255};
static const SDL_Color SEL_BG = {56, 62, 76, 255};
static const SDL_Color ACCENT = {255, 140, 66, 255};
static const SDL_Color TEXT = {232, 234, 238, 255};
static const SDL_Color DIM = {140, 146, 156, 255};
static const SDL_Color TRACK = {48, 52, 62, 255};

// touch zones of the now-playing bar
static const SDL_Rect ZONE_PREV = {884, 462, 32, 24};
static const SDL_Rect ZONE_PLAY = {920, 462, 32, 24};
static const SDL_Rect ZONE_NEXT = {884, 490, 32, 24};
static const SDL_Rect ZONE_STOP = {920, 490, 32, 24};
static const SDL_Rect ZONE_PROGRESS = {92, 508, 780, 26};
static const SDL_Rect BAR_PROGRESS = {92, 518, 780, 6};

// ------------------------------------------------------------------- cache

struct RowTex {
    int index = -1;
    bool selected = false;
    SDL_Texture* tex = nullptr;
};

static const int TEX_CACHE_SLOTS = 48;

struct RowCache {
    int next = 0;
    RowTex slots[TEX_CACHE_SLOTS];

    SDL_Texture* find(int index, bool sel) const {
        for (int i = 0; i < TEX_CACHE_SLOTS; ++i)
            if (slots[i].tex && slots[i].index == index && slots[i].selected == sel)
                return slots[i].tex;
        return nullptr;
    }
    void insert(int index, bool sel, SDL_Texture* tex) {
        int s = next;
        next = (next + 1) % TEX_CACHE_SLOTS;
        if (slots[s].tex) SDL_DestroyTexture(slots[s].tex);
        slots[s].index = index;
        slots[s].selected = sel;
        slots[s].tex = tex;
    }
    void clear() {
        for (int i = 0; i < TEX_CACHE_SLOTS; ++i) {
            if (slots[i].tex) {
                SDL_DestroyTexture(slots[i].tex);
                slots[i].tex = nullptr;
                slots[i].index = -1;
            }
        }
    }
};

// --------------------------------------------------------------------- app

struct App {
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    TTF_Font* fontSmall = nullptr; // 16
    TTF_Font* font = nullptr;      // 21
    TTF_Font* fontBold = nullptr;  // 23

    Player player;
    Browser browser;

    std::vector<std::string> playlist;
    int playlistIndex = -1;
    std::string currentPath;
    TrackMeta meta;
    SDL_Texture* coverTex = nullptr;

    RowCache rowCache;
    int listScroll = 0;
    bool listDirty = true;
    bool barDirty = true;
    bool quitting = false;

    // held-key auto-repeat (D-pad up/down)
    int heldDir = 0;
    Uint32 heldStart = 0;
    bool heldRepeated = false;

    // progress bar dragging
    bool seeking = false;
};

enum class Action {
    None, Up, Down, Left, Right, Activate, Back, PlayPause, Stop,
    Next, Prev, Repeat, Quit
};

// ------------------------------------------------------------ text helpers

static SDL_Texture* makeText(SDL_Renderer* ren, TTF_Font* font,
                             const std::string& s, SDL_Color c) {
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, s.c_str(), c);
    if (!surf) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
    SDL_FreeSurface(surf);
    return tex;
}

static int textWidth(TTF_Font* font, const std::string& s) {
    int w = 0;
    TTF_SizeUTF8(font, s.c_str(), &w, nullptr);
    return w > 0 ? w : 0;
}

static std::string truncateText(TTF_Font* font, const std::string& s, int maxW) {
    if (textWidth(font, s) <= maxW) return s;
    std::string t = s;
    while (t.size() > 1) {
        t.pop_back();
        if (textWidth(font, t + "…") <= maxW) return t + "…";
    }
    return "…";
}

static void drawText(SDL_Renderer* ren, TTF_Font* font, const std::string& s,
                     int x, int y, SDL_Color c) {
    SDL_Texture* t = makeText(ren, font, s, c);
    if (!t) return;
    int w, h;
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderCopy(ren, t, nullptr, &r);
    SDL_DestroyTexture(t);
}

static void drawTextCentered(SDL_Renderer* ren, TTF_Font* font,
                             const std::string& s, int cx, int cy, SDL_Color c) {
    SDL_Texture* t = makeText(ren, font, s, c);
    if (!t) return;
    int w, h;
    SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_Rect r = {cx - w / 2, cy - h / 2, w, h};
    SDL_RenderCopy(ren, t, nullptr, &r);
    SDL_DestroyTexture(t);
}

static std::string fmtTime(double sec) {
    int s = (int)sec;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}

// ---------------------------------------------------------------- file utils

static bool dirExists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static std::string assetDir() {
    char* base = SDL_GetBasePath();
    if (base) {
        std::string cand = std::string(base) + "assets/";
        SDL_free(base);
        if (dirExists(cand)) return cand;
    }
    return "assets/";
}

static bool isM3u(const std::string& path) {
    std::string ext = path.substr(path.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == "m3u" || ext == "m3u8";
}

static std::string findCoverFile(const std::string& audioPath) {
    static const char* names[] = {"cover.jpg", "cover.png", "cover.jpeg",
                                  "folder.jpg", "front.jpg", "front.png"};
    std::string dir = audioPath.substr(0, audioPath.find_last_of('/'));
    for (const char* n : names) {
        std::string p = dir + "/" + n;
        FILE* f = std::fopen(p.c_str(), "rb");
        if (f) {
            std::fclose(f);
            return p;
        }
    }
    std::string base = audioPath.substr(0, audioPath.find_last_of('.'));
    for (const char* ext : {".jpg", ".png", ".jpeg"}) {
        std::string p = base + ext;
        FILE* f = std::fopen(p.c_str(), "rb");
        if (f) {
            std::fclose(f);
            return p;
        }
    }
    return "";
}

// ----------------------------------------------------------------- playback

static void loadCover(App& a) {
    if (a.coverTex) {
        SDL_DestroyTexture(a.coverTex);
        a.coverTex = nullptr;
    }
    if (a.meta.hasCover()) {
        SDL_RWops* rw = SDL_RWFromConstMem(a.meta.cover.data(), (int)a.meta.cover.size());
        if (rw) a.coverTex = IMG_LoadTexture_RW(a.ren, rw, 1);
        if (a.coverTex) return;
    }
    std::string cf = findCoverFile(a.currentPath);
    if (!cf.empty()) a.coverTex = IMG_LoadTexture(a.ren, cf.c_str());
}

static void playFile(App& a, const std::string& path) {
    if (!a.player.load(path)) return;
    a.currentPath = path;
    a.meta = readTrackMeta(path);
    loadCover(a);
    a.barDirty = true;

    for (size_t i = 0; i < a.playlist.size(); ++i) {
        if (a.playlist[i] == path) {
            a.playlistIndex = (int)i;
            return;
        }
    }
    a.playlist.push_back(path);
    a.playlistIndex = (int)a.playlist.size() - 1;
}

static void playM3u(App& a, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    a.playlist.clear();
    a.playlistIndex = -1;
    std::string dir = path.substr(0, path.find_last_of('/'));
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
            s.pop_back();
        if (s.empty() || s[0] == '#') continue;
        if (s[0] != '/' && s.find(":/") == std::string::npos) s = dir + "/" + s;
        a.playlist.push_back(s);
    }
    std::fclose(f);
    if (!a.playlist.empty()) playFile(a, a.playlist[0]);
}

static void nextTrack(App& a, bool wrap) {
    if (a.playlist.empty()) return;
    int n = (int)a.playlist.size();
    int ni = (a.playlistIndex < 0) ? 0 : a.playlistIndex + 1;
    if (ni >= n) {
        if (!wrap) {
            a.player.stop();
            a.currentPath.clear();
            a.barDirty = true;
            return;
        }
        ni = 0;
    }
    playFile(a, a.playlist[ni]);
}

static void prevTrack(App& a) {
    if (a.playlist.empty() || a.playlistIndex < 0) return;
    int ni = a.playlistIndex - 1;
    if (ni < 0) ni = (int)a.playlist.size() - 1;
    playFile(a, a.playlist[ni]);
}

// -------------------------------------------------------------------- input

static Action mapControllerButton(Uint8 b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return Action::Up;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Action::Down;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Action::Left;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Action::Right;
        case SDL_CONTROLLER_BUTTON_A: return Action::Activate;    // Cross
        case SDL_CONTROLLER_BUTTON_B: return Action::Back;        // Circle
        case SDL_CONTROLLER_BUTTON_X: return Action::Stop;        // Square
        case SDL_CONTROLLER_BUTTON_Y: return Action::PlayPause;   // Triangle
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Action::Prev;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Action::Next;
        case SDL_CONTROLLER_BUTTON_BACK: return Action::Repeat;   // Select
        case SDL_CONTROLLER_BUTTON_START: return Action::Quit;    // Start
        default: return Action::None;
    }
}

static Action mapKey(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: return Action::Up;
        case SDLK_DOWN: return Action::Down;
        case SDLK_LEFT: return Action::Left;
        case SDLK_RIGHT: return Action::Right;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return Action::Activate;
        case SDLK_BACKSPACE: return Action::Back;
        case SDLK_SPACE: return Action::PlayPause;
        case SDLK_s: return Action::Stop;
        case SDLK_n: return Action::Next;
        case SDLK_p: return Action::Prev;
        case SDLK_r: return Action::Repeat;
        case SDLK_ESCAPE: return Action::Quit;
        default: return Action::None;
    }
}

static void activateSelection(App& a) {
    const Entry* e = a.browser.selected();
    if (!e) return;
    if (e->isDir) {
        if (e->name == "..") {
            if (a.browser.goUp()) a.listDirty = true;
        } else if (a.browser.enterSelectedDir()) {
            a.listDirty = true;
        }
    } else {
        if (isM3u(e->path)) playM3u(a, e->path);
        else playFile(a, e->path);
        a.barDirty = true;
    }
}

static void performAction(App& a, Action act) {
    bool trackLoaded = a.player.loaded();
    switch (act) {
        case Action::Up:
            if (trackLoaded) a.player.setVolume(a.player.volume() + 0.05f);
            else { a.browser.move(-1); a.listDirty = true; }
            a.barDirty = true;
            break;
        case Action::Down:
            if (trackLoaded) a.player.setVolume(a.player.volume() - 0.05f);
            else { a.browser.move(1); a.listDirty = true; }
            a.barDirty = true;
            break;
        case Action::Left: a.player.seekRelative(-5.0); a.barDirty = true; break;
        case Action::Right: a.player.seekRelative(5.0); a.barDirty = true; break;
        case Action::Activate: activateSelection(a); break;
        case Action::Back:
            if (a.browser.goUp()) a.listDirty = true;
            break;
        case Action::PlayPause: a.player.togglePause(); a.barDirty = true; break;
        case Action::Stop:
            a.player.stop();
            a.currentPath.clear();
            if (a.coverTex) {
                SDL_DestroyTexture(a.coverTex);
                a.coverTex = nullptr;
            }
            a.barDirty = true;
            break;
        case Action::Next: nextTrack(a, false); break;
        case Action::Prev: prevTrack(a); break;
        case Action::Repeat: a.player.cycleRepeat(); a.barDirty = true; break;
        case Action::Quit: a.quitting = true; break;
        default: break;
    }
}

static void updateHeld(App& a) {
    if (a.heldDir == 0) return;
    Uint32 now = SDL_GetTicks();
    Uint32 interval = a.heldRepeated ? 90 : 350;
    if (now - a.heldStart >= interval) {
        a.heldStart = now;
        a.heldRepeated = true;
        performAction(a, a.heldDir > 0 ? Action::Down : Action::Up);
    }
}

static bool inRect(int x, int y, const SDL_Rect& r) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static void pointerPos(const SDL_Event& ev, int& x, int& y) {
    if (ev.type == SDL_FINGERDOWN || ev.type == SDL_FINGERMOTION || ev.type == SDL_FINGERUP) {
        x = (int)(ev.tfinger.x * W);
        y = (int)(ev.tfinger.y * H);
    } else {
        x = ev.button.x;
        y = ev.button.y;
    }
}

static void handlePointer(App& a, const SDL_Event& ev) {
    int x, y;
    pointerPos(ev, x, y);

    if (ev.type == SDL_FINGERDOWN || ev.type == SDL_MOUSEBUTTONDOWN) {
        if (inRect(x, y, ZONE_PREV)) { prevTrack(a); return; }
        if (inRect(x, y, ZONE_PLAY)) { a.player.togglePause(); a.barDirty = true; return; }
        if (inRect(x, y, ZONE_NEXT)) { nextTrack(a, false); return; }
        if (inRect(x, y, ZONE_STOP)) { performAction(a, Action::Stop); return; }
        if (y >= BAR_TOP) {
            if (inRect(x, y, ZONE_PROGRESS) && a.player.loaded() && a.player.length() > 0) {
                double frac = (double)(x - BAR_PROGRESS.x) / BAR_PROGRESS.w;
                frac = std::max(0.0, std::min(1.0, frac));
                a.player.seek(frac * a.player.length());
                a.seeking = true;
                a.barDirty = true;
            }
            return;
        }
        if (y >= LIST_TOP && y < BAR_TOP) {
            int row = (y - LIST_TOP) / ROW_H + a.listScroll;
            if (row >= 0 && row < (int)a.browser.entries().size()) {
                a.browser.setIndex(row);
                activateSelection(a);
                a.listDirty = true;
            }
        }
    } else if ((ev.type == SDL_FINGERMOTION || ev.type == SDL_MOUSEMOTION) && a.seeking &&
               a.player.loaded() && a.player.length() > 0) {
        double frac = (double)(x - BAR_PROGRESS.x) / BAR_PROGRESS.w;
        frac = std::max(0.0, std::min(1.0, frac));
        a.player.seek(frac * a.player.length());
        a.barDirty = true;
    } else if (ev.type == SDL_FINGERUP || ev.type == SDL_MOUSEBUTTONUP) {
        a.seeking = false;
    }
}

static void handleEvents(App& a) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                a.quitting = true;
                break;
            case SDL_CONTROLLERBUTTONDOWN: {
                Action act = mapControllerButton(ev.cbutton.button);
                performAction(a, act);
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP ||
                    ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                    a.heldDir = (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) ? -1 : 1;
                    a.heldStart = SDL_GetTicks();
                    a.heldRepeated = false;
                }
                break;
            }
            case SDL_CONTROLLERBUTTONUP:
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP ||
                    ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                    a.heldDir = 0;
                break;
            case SDL_KEYDOWN:
                if (ev.key.repeat) break;
                performAction(a, mapKey(ev.key.keysym.sym));
                if (ev.key.keysym.sym == SDLK_UP) {
                    a.heldDir = -1;
                    a.heldStart = SDL_GetTicks();
                    a.heldRepeated = false;
                } else if (ev.key.keysym.sym == SDLK_DOWN) {
                    a.heldDir = 1;
                    a.heldStart = SDL_GetTicks();
                    a.heldRepeated = false;
                }
                break;
            case SDL_KEYUP:
                if (ev.key.keysym.sym == SDLK_UP || ev.key.keysym.sym == SDLK_DOWN)
                    a.heldDir = 0;
                break;
            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
            case SDL_FINGERUP:
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEMOTION:
            case SDL_MOUSEBUTTONUP:
                handlePointer(a, ev);
                break;
            case SDL_MOUSEWHEEL:
                a.browser.move(ev.wheel.y > 0 ? -3 : 3);
                a.listDirty = true;
                break;
            default:
                break;
        }
    }
}

// ------------------------------------------------------------------ render

static void renderHeader(App& a) {
    drawText(a.ren, a.fontBold, "Vita Music", 12, 6, ACCENT);
    std::string path = truncateText(a.fontSmall, a.browser.dir(), 560);
    drawText(a.ren, a.fontSmall, path, 12, 38, DIM);

    char buf[64];
    const char* rm = a.player.repeat() == RepeatMode::Off ? "OFF"
                     : a.player.repeat() == RepeatMode::All ? "ALL" : "ONE";
    std::snprintf(buf, sizeof buf, "Vol %d%%   RPT %s",
                  (int)(a.player.volume() * 100), rm);
    int w = textWidth(a.fontSmall, buf);
    drawText(a.ren, a.fontSmall, buf, W - 12 - w, 38, DIM);
}

static void renderList(App& a) {
    const auto& items = a.browser.entries();
    int visible = (BAR_TOP - LIST_TOP) / ROW_H;

    if (items.empty()) {
        drawTextCentered(a.ren, a.font,
                         "Пусто — закинь музыку в ux0:/music",
                         W / 2, LIST_TOP + (BAR_TOP - LIST_TOP) / 2, DIM);
        return;
    }

    int maxScroll = std::max(0, (int)items.size() - visible);
    a.listScroll = std::min(a.listScroll, maxScroll);
    if (a.browser.index() < a.listScroll) a.listScroll = a.browser.index();
    if (a.browser.index() >= a.listScroll + visible)
        a.listScroll = a.browser.index() - visible + 1;
    if (a.listScroll < 0) a.listScroll = 0;

    for (int v = 0; v < visible; ++v) {
        int idx = a.listScroll + v;
        if (idx >= (int)items.size()) break;
        const Entry& e = items[idx];
        bool sel = (idx == a.browser.index());
        int y = LIST_TOP + v * ROW_H;

        if (sel) {
            SDL_SetRenderDrawColor(a.ren, SEL_BG.r, SEL_BG.g, SEL_BG.b, 255);
            SDL_Rect r = {8, y + 1, W - 16, ROW_H - 2};
            SDL_RenderFillRect(a.ren, &r);
        }

        SDL_Texture* tex = a.rowCache.find(idx, sel);
        if (!tex) {
            std::string label;
            SDL_Color col = TEXT;
            if (e.isDir) {
                label = e.name + "/";
                col = sel ? TEXT : DIM;
            } else {
                label = "♪ " + e.name;
                if (!a.currentPath.empty() && e.path == a.currentPath) col = ACCENT;
            }
            label = truncateText(a.font, label, W - 200);
            tex = makeText(a.ren, a.font, label, col);
            a.rowCache.insert(idx, sel, tex);
        }
        if (tex) {
            int tw, th;
            SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
            SDL_Rect r = {16, y + (ROW_H - th) / 2, tw, th};
            SDL_RenderCopy(a.ren, tex, nullptr, &r);
        }
    }
}

static void drawButton(App& a, const SDL_Rect& r, const std::string& glyph,
                       bool active) {
    SDL_SetRenderDrawColor(a.ren, active ? 62 : 40, active ? 70 : 44,
                           active ? 86 : 54, 255);
    SDL_RenderFillRect(a.ren, &r);
    drawTextCentered(a.ren, a.fontSmall, glyph, r.x + r.w / 2, r.y + r.h / 2, TEXT);
}

static void renderBar(App& a) {
    SDL_SetRenderDrawColor(a.ren, PANEL.r, PANEL.g, PANEL.b, 255);
    SDL_Rect p = {0, BAR_TOP, W, H - BAR_TOP};
    SDL_RenderFillRect(a.ren, &p);
    SDL_SetRenderDrawColor(a.ren, 60, 64, 74, 255);
    SDL_RenderDrawLine(a.ren, 0, BAR_TOP, W, BAR_TOP);

    // cover art
    SDL_Rect cover = {6, BAR_TOP + 6, 72, 72};
    if (a.coverTex) {
        int cw, ch;
        SDL_QueryTexture(a.coverTex, nullptr, nullptr, &cw, &ch);
        if (cw > 0 && ch > 0) {
            double s = std::min(72.0 / cw, 72.0 / ch);
            int dw = (int)(cw * s), dh = (int)(ch * s);
            SDL_Rect dst = {cover.x + (72 - dw) / 2, cover.y + (72 - dh) / 2, dw, dh};
            SDL_RenderCopy(a.ren, a.coverTex, nullptr, &dst);
        }
    } else {
        SDL_SetRenderDrawColor(a.ren, 36, 39, 48, 255);
        SDL_RenderFillRect(a.ren, &cover);
        drawTextCentered(a.ren, a.font, "♪", cover.x + 36, cover.y + 30, DIM);
    }
    SDL_SetRenderDrawColor(a.ren, 70, 74, 84, 255);
    SDL_RenderDrawRect(a.ren, &cover);

    // title / artist
    std::string title = a.meta.title.empty() ? "—" : a.meta.title;
    std::string sub = a.meta.artist;
    if (!a.meta.album.empty())
        sub += a.meta.artist.empty() ? a.meta.album : " · " + a.meta.album;
    title = truncateText(a.fontBold, title, 780);
    sub = truncateText(a.fontSmall, sub, 780);
    drawText(a.ren, a.fontBold, title, 92, BAR_TOP + 6, TEXT);
    if (!sub.empty()) drawText(a.ren, a.fontSmall, sub, 92, BAR_TOP + 38, DIM);

    // progress
    SDL_SetRenderDrawColor(a.ren, TRACK.r, TRACK.g, TRACK.b, 255);
    SDL_RenderFillRect(a.ren, &BAR_PROGRESS);
    if (a.player.loaded() && a.player.length() > 0) {
        double frac = a.player.position() / a.player.length();
        frac = std::max(0.0, std::min(1.0, frac));
        SDL_Rect fill = {BAR_PROGRESS.x, BAR_PROGRESS.y,
                         (int)(BAR_PROGRESS.w * frac), BAR_PROGRESS.h};
        SDL_SetRenderDrawColor(a.ren, ACCENT.r, ACCENT.g, ACCENT.b, 255);
        SDL_RenderFillRect(a.ren, &fill);
    }

    // time
    std::string t = fmtTime(a.player.position());
    if (a.player.loaded() && a.player.length() > 0)
        t += " / " + fmtTime(a.player.length());
    drawText(a.ren, a.fontSmall, t, 92, BAR_TOP + 62, DIM);

    // buttons
    drawButton(a, ZONE_PREV, "◀◀", false);
    drawButton(a, ZONE_PLAY, a.player.playing() ? "▮▮" : "▶", a.player.loaded());
    drawButton(a, ZONE_NEXT, "▶▶", false);
    drawButton(a, ZONE_STOP, "■", false);
}

static void render(App& a) {
    SDL_SetRenderDrawColor(a.ren, BG.r, BG.g, BG.b, 255);
    SDL_RenderClear(a.ren);
    renderHeader(a);
    renderList(a);
    renderBar(a);
    SDL_RenderPresent(a.ren);
}

// -------------------------------------------------------------------- init

static bool initApp(App& a, int argc, char** argv) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK |
                 SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    SDL_DisableScreenSaver();

    Uint32 winFlags = SDL_WINDOW_SHOWN;
#ifndef __VITA__
    winFlags |= SDL_WINDOW_RESIZABLE;
#endif
    a.win = SDL_CreateWindow("Vita Music", SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, W, H, winFlags);
    if (!a.win) {
        SDL_Log("Window failed: %s", SDL_GetError());
        return false;
    }
    a.ren = SDL_CreateRenderer(a.win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!a.ren) a.ren = SDL_CreateRenderer(a.win, -1, SDL_RENDERER_SOFTWARE);
    if (!a.ren) {
        SDL_Log("Renderer failed: %s", SDL_GetError());
        return false;
    }
    SDL_RenderSetLogicalSize(a.ren, W, H);

    if (TTF_Init() != 0) {
        SDL_Log("TTF_Init failed: %s", SDL_GetError());
        return false;
    }
    int imgFlags = IMG_INIT_JPG | IMG_INIT_PNG;
    if ((IMG_Init(imgFlags) & imgFlags) != imgFlags) {
        SDL_Log("IMG_Init failed: %s", IMG_GetError());
        return false;
    }

    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        SDL_GameControllerOpen(i);

    std::string fonts = assetDir() + "fonts/";
    a.fontSmall = TTF_OpenFont((fonts + "DejaVuSans.ttf").c_str(), 16);
    a.font = TTF_OpenFont((fonts + "DejaVuSans.ttf").c_str(), 21);
    a.fontBold = TTF_OpenFont((fonts + "DejaVuSans-Bold.ttf").c_str(), 23);
    if (!a.font || !a.fontSmall || !a.fontBold) {
        SDL_Log("Failed to load fonts from %s", fonts.c_str());
        return false;
    }

    if (!a.player.init()) SDL_Log("Warning: audio init failed");

    std::string startDir;
    if (argc > 1) {
        startDir = argv[1];
#ifdef __VITA__
    } else if (dirExists("ux0:/music")) {
        startDir = "ux0:/music";
    } else {
        startDir = "ux0:";
#else
    } else {
        const char* home = std::getenv("HOME");
        if (home) {
            std::string m = std::string(home) + "/Music";
            if (dirExists(m)) startDir = m;
        }
        if (startDir.empty()) startDir = ".";
#endif
    }
    a.browser.setDir(startDir);
    return true;
}

static void shutdownApp(App& a) {
    a.rowCache.clear();
    if (a.coverTex) SDL_DestroyTexture(a.coverTex);
    a.player.shutdown();
    if (a.font) TTF_CloseFont(a.font);
    if (a.fontSmall) TTF_CloseFont(a.fontSmall);
    if (a.fontBold) TTF_CloseFont(a.fontBold);
    TTF_Quit();
    IMG_Quit();
    if (a.ren) SDL_DestroyRenderer(a.ren);
    if (a.win) SDL_DestroyWindow(a.win);
    SDL_Quit();
}

// -------------------------------------------------------------------- main

int main(int argc, char** argv) {
    App a;
    if (!initApp(a, argc, argv)) return 1;

    while (!a.quitting) {
        handleEvents(a);
        updateHeld(a);
        a.player.update();

        if (a.player.ended()) {
            switch (a.player.repeat()) {
                case RepeatMode::One:
                    a.player.seek(0);
                    a.player.play();
                    break;
                case RepeatMode::All: nextTrack(a, true); break;
                case RepeatMode::Off: nextTrack(a, false); break;
            }
            a.barDirty = true;
        }

        render(a);
        SDL_Delay(16);
    }

    shutdownApp(a);
    return 0;
}
