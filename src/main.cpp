// Vita Music — Apple Music-style audio player for PS Vita (homebrew).
// SDL2 UI + SoLoud audio (Vita) / SDL2_mixer (desktop testing).

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#ifdef __VITA__
#include <psp2/appmgr.h>
#endif

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <string>
#include <vector>

#include "app.h"
#include "ime.h"
#include "screens.h"
#include "tags.h"
#include "ui.h"

// -------------------------------------------------------------------- rng

static std::mt19937& rng() {
    static std::mt19937 r((unsigned)std::time(nullptr) ^ 0x9e3779b9u);
    return r;
}

// ------------------------------------------------------------------ logging

// All SDL_Log output also lands in <pref>/log.txt so diagnostics can be
// read on the device itself (VitaShell opens it as a text file).
static FILE* g_logFile = nullptr;

static void logToFile(void*, int, SDL_LogPriority, const char* message) {
    if (g_logFile) {
        std::fprintf(g_logFile, "%s\n", message);
        std::fflush(g_logFile);
    }
    std::fprintf(stderr, "%s\n", message);
}

// -------------------------------------------------------------- dir utils

static bool dirExists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static void ensureDir(const std::string& p) {
    if (p.empty() || p == "/" || p == ".") return;
    // create every path component, ignoring errors (may already exist)
    std::string acc;
    size_t i = 0;
    while (i < p.size()) {
        size_t slash = p.find('/', i);
        std::string part = p.substr(i, slash == std::string::npos ? std::string::npos : slash - i);
        acc += (acc.empty() ? "" : "/") + part;
        if (!part.empty() && part != ".") mkdir(acc.c_str(), 0777);
        if (slash == std::string::npos) break;
        i = slash + 1;
    }
}

std::string assetDir() {
    // 1. next to the executable (the CMake host build copies assets there;
    //    on Vita this is app0:/assets from the VPK)
    char* base = SDL_GetBasePath();
    if (base) {
        std::string cand = std::string(base) + "assets/";
        SDL_free(base);
        if (dirExists(cand)) return cand;
    }
    // 2. relative to the current directory (running from the source root)
    if (dirExists("assets/")) return "assets/";
    // 3. one level up (running from a build subdirectory)
    if (dirExists("../assets/")) return "../assets/";
    return "assets/";
}

// -------------------------------------------------------------- app state

std::string App::prefDir() const {
    char* p = SDL_GetPrefPath("sk1lizz", "VitaMusic");
    std::string s = p ? p : ".";
    if (p) SDL_free(p);
    return s;
}

void App::openScreen(ScreenId id, bool pushBack) {
    miniFocus = false;
    if (pushBack && screen != id) backStack.push_back(screen);
    if (screen != id) {
        screensGet(screen)->leave(*this);
        screen = id;
        screensGet(id)->enter(*this);
    }
}

void App::goBack() {
    while (!backStack.empty() && backStack.back() == screen) backStack.pop_back();
    if (backStack.empty()) return;
    ScreenId id = backStack.back();
    backStack.pop_back();
    openScreen(id, false);
}

void App::startQueue(const std::vector<std::string>& paths, int startIdx, bool shuf) {
    if (paths.empty()) return;
    baseQueue = paths;
    shuffle = shuf;
    queue = baseQueue;
    if (shuf) std::shuffle(queue.begin(), queue.end(), rng());

    startIdx = std::max(0, std::min(startIdx, (int)paths.size() - 1));
    if (shuf) {
        queuePos = -1;
        const std::string& want = baseQueue[startIdx];
        for (size_t i = 0; i < queue.size(); ++i)
            if (queue[i] == want) {
                queuePos = (int)i;
                break;
            }
        if (queuePos < 0) queuePos = 0;
    } else {
        queuePos = startIdx;
    }
    playAt(queuePos);
}

void App::playAt(int idx) {
    if (idx < 0 || idx >= (int)queue.size()) return;
    queuePos = idx;
    currentPath = queue[idx];

    // Update metadata even if decoding fails — the UI must stay consistent.
    const LibraryTrack* t = library.findByPath(currentPath);
    if (t) {
        currentMeta = *t;
    } else {
        TrackMeta m = readTrackMeta(currentPath);
        currentMeta = LibraryTrack(currentPath, m.title, m.artist, m.album,
                                   m.genre, m.trackNo);
    }
    loadCoverForCurrent();
    ++trackEpoch; // invalidate cached row textures (current-track highlight)
    bool ok = player.load(currentPath);
    SDL_Log("playAt %d/%d: %s -> %s", queuePos, (int)queue.size(),
            currentPath.c_str(), ok ? "ok" : "LOAD FAILED");
}

void App::nextTrack() {
    if (queue.empty()) return;
    playAt((queuePos + 1) % (int)queue.size());
}

void App::prevTrack() {
    if (queue.empty()) return;
    if (queuePos < 0) playAt(0);
    else playAt((queuePos - 1 + (int)queue.size()) % (int)queue.size());
}

void App::toggleShuffle() {
    if (queue.empty()) {
        startQueue(library.allTracksInOrder(), 0, true);
        return;
    }
    shuffle = !shuffle;
    std::string cur = currentPath;
    queue = baseQueue;
    if (shuffle) std::shuffle(queue.begin(), queue.end(), rng());
    queuePos = -1;
    for (size_t i = 0; i < queue.size(); ++i)
        if (queue[i] == cur) {
            queuePos = (int)i;
            break;
        }
}

void App::loadCoverForCurrent() {
    currentCoverPath.clear();
    if (coverMem) {
        SDL_DestroyTexture(coverMem);
        coverMem = nullptr;
    }
    const LibraryTrack* t = library.findByPath(currentPath);
    if (t) {
        for (size_t i = 0; i < library.tracks.size(); ++i) {
            if (library.tracks[i].path == t->path) {
                int aid = library.albumForTrack((int)i);
                if (aid >= 0 && !library.albums[aid].coverPath.empty())
                    currentCoverPath = library.albums[aid].coverPath;
                break;
            }
        }
    }
    if (currentCoverPath.empty()) currentCoverPath = uiFindCoverFile(currentPath);
    if (currentCoverPath.empty()) {
        TrackMeta m = readTrackMeta(currentPath);
        if (m.hasCover()) {
            SDL_RWops* rw = SDL_RWFromConstMem(m.cover.data(), (int)m.cover.size());
            if (rw) coverMem = IMG_LoadTexture_RW(ren, rw, 1);
        }
    }
}

// ------------------------------------------------------------ text input

void executeTextResult(App& a, TextAction act, const std::string& val);

void requestText(App& a) {
#ifdef __VITA__
    std::string out;
    if (vitaShowTextInput(a.textTitle, a.textBuf, out)) {
        TextAction act = a.textAction;
        a.textAction = TextAction::None;
        executeTextResult(a, act, out);
    }
    a.textAction = TextAction::None;
#else
    a.textInput = true;
    SDL_StartTextInput();
#endif
}

void executeTextResult(App& a, TextAction act, const std::string& val) {
    switch (act) {
        case TextAction::NewPlaylist: {
            Playlist* p = a.playlists.create(val);
            if (p) {
                for (size_t i = 0; i < a.playlists.all().size(); ++i)
                    if (a.playlists.all()[i].id == p->id) {
                        a.currentPlaylist = (int)i;
                        break;
                    }
                a.openScreen(ScreenId::Playlist, true);
            }
            break;
        }
        case TextAction::NewPlaylistAdd: {
            Playlist* p = a.playlists.create(val);
            if (p)
                for (const std::string& t : a.pendingAdd)
                    a.playlists.addTrack(*p, t);
            a.pendingAdd.clear();
            break;
        }
        case TextAction::RenamePlaylist: {
            int i = a.currentPlaylist;
            if (i >= 0 && i < (int)a.playlists.all().size())
                a.playlists.rename(a.playlists.all()[i], val);
            break;
        }
        default:
            break;
    }
}

// ---------------------------------------------------------------- dialogs

static void chooseConfirm(App& a) {
    int n = (int)a.playlists.all().size();
    if (a.chooseIndex < n) {
        Playlist& p = a.playlists.all()[a.chooseIndex];
        for (const std::string& t : a.pendingAdd) a.playlists.addTrack(p, t);
        a.chooseOpen = false;
        a.pendingAdd.clear();
    } else if (a.chooseIndex == n) {
        a.chooseOpen = false;
        a.textTitle = "Название плейлиста";
        a.textBuf.clear();
        a.textAction = TextAction::NewPlaylistAdd;
        requestText(a);
    } else {
        a.chooseOpen = false;
        a.pendingAdd.clear();
    }
}

static void confirmResult(App& a, bool yes) {
    a.confirmOpen = false;
    if (!yes) return;
    int i = a.currentPlaylist;
    if (i >= 0 && i < (int)a.playlists.all().size())
        a.playlists.remove(a.playlists.all()[i].id);
    a.currentPlaylist = -1;
    a.openScreen(ScreenId::Playlists, false);
}

// ------------------------------------------------------------------ input

static Action mapControllerButton(Uint8 b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return Action::Up;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Action::Down;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Action::Left;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Action::Right;
        case SDL_CONTROLLER_BUTTON_A: return Action::Cross;
        case SDL_CONTROLLER_BUTTON_B: return Action::Circle;
        case SDL_CONTROLLER_BUTTON_X: return Action::Square;
        case SDL_CONTROLLER_BUTTON_Y: return Action::Triangle;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Action::L;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Action::R;
        case SDL_CONTROLLER_BUTTON_BACK: return Action::Select;
        case SDL_CONTROLLER_BUTTON_START: return Action::Start;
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
        case SDLK_KP_ENTER: return Action::Cross;
        case SDLK_BACKSPACE: return Action::Circle;
        case SDLK_s: return Action::Square;
        case SDLK_t: return Action::Triangle;
        case SDLK_n: return Action::R;
        case SDLK_p: return Action::L;
        case SDLK_f: return Action::Select;
        case SDLK_o: return Action::Start;
        case SDLK_ESCAPE: return Action::Quit;
        default: return Action::None;
    }
}

static void doAction(App& a, Action act) {
    if (a.chooseOpen) {
        int n = (int)a.playlists.all().size();
        if (act == Action::Down && a.chooseIndex < n + 1) a.chooseIndex++;
        else if (act == Action::Up && a.chooseIndex > 0) a.chooseIndex--;
        else if (act == Action::Cross) chooseConfirm(a);
        else if (act == Action::Circle) {
            a.chooseOpen = false;
            a.pendingAdd.clear();
        }
        return;
    }
    if (a.confirmOpen) {
        if (act == Action::Left || act == Action::Right || act == Action::Up ||
            act == Action::Down) {
            a.confirmYesFocus = !a.confirmYesFocus;
        } else if (act == Action::Cross) {
            confirmResult(a, a.confirmYesFocus);
        } else if (act == Action::Circle) {
            a.confirmOpen = false;
        }
        return;
    }
    if (a.textInput) return; // desktop typing consumes the rest

    switch (act) {
        case Action::L: a.prevTrack(); return;
        case Action::R: a.nextTrack(); return;
        case Action::Select: a.toggleShuffle(); return;
        case Action::Start:
            if (a.screen == ScreenId::FullPlayer) {
                a.openScreen(a.prevScreen, false);
            } else if (a.screen != ScreenId::Scan) {
                a.prevScreen = a.screen;
                a.openScreen(ScreenId::FullPlayer, false);
            }
            return;
        case Action::Triangle:
            if (a.screen == ScreenId::Library) a.openScreen(ScreenId::Playlists, false);
            else if (a.screen == ScreenId::Playlists) a.openScreen(ScreenId::Library, false);
            return;
        case Action::Quit: a.quitting = true; return;
        default: break;
    }

    if (a.miniFocus) {
        switch (act) {
            case Action::Up: a.miniFocus = false; break;
            case Action::Left:
            case Action::Right: a.miniFocusBtn = !a.miniFocusBtn; break;
            case Action::Cross:
                if (a.miniFocusBtn) a.nextTrack();
                else a.player.togglePause();
                break;
            default: break;
        }
        return;
    }

    Screen* s = screensGet(a.screen);
    switch (act) {
        case Action::Up: s->onDpad(a, 0, -1); break;
        case Action::Down:
            if (s->onDpad(a, 0, 1)) a.miniFocus = true;
            break;
        case Action::Left: s->onDpad(a, -1, 0); break;
        case Action::Right: s->onDpad(a, 1, 0); break;
        case Action::Cross: s->onCross(a); break;
        case Action::Square: s->onSquare(a); break;
        case Action::Circle: s->onBack(a); break;
        default: break;
    }
}

enum { TD = 0, TM = 1, TU = 2 };

static void doTouch(App& a, int x, int y, int kind) {
    if (a.chooseOpen) {
        if (kind == TD) {
            SDL_Rect panel = screensChoosePanelRect();
            int y0 = panel.y + 60;
            int n = (int)a.playlists.all().size();
            int rows = n + 2;
            if (x >= panel.x && x < panel.x + panel.w && y >= y0 &&
                y < y0 + 6 * 44) {
                int idx = screensChooseScroll(a) + (y - y0) / 44;
                if (idx < rows) {
                    a.chooseIndex = idx;
                    chooseConfirm(a);
                }
            } else if (!uiInRect(x, y, panel)) {
                // tapped outside the dialog — cancel
                a.chooseOpen = false;
                a.pendingAdd.clear();
            }
        }
        return;
    }
    if (a.confirmOpen) {
        if (kind == TD) {
            if (uiInRect(x, y, screensConfirmYesRect())) confirmResult(a, true);
            else if (uiInRect(x, y, screensConfirmNoRect())) confirmResult(a, false);
        }
        return;
    }
    if (a.textInput) return;

    if (a.screen != ScreenId::FullPlayer && a.screen != ScreenId::Scan) {
        if (kind == TD && y >= MINI_Y) {
            if (uiInRect(x, y, screensMiniPlayRect())) {
                a.player.togglePause();
                return;
            }
            if (uiInRect(x, y, screensMiniNextRect())) {
                a.nextTrack();
                return;
            }
            a.prevScreen = a.screen;
            a.openScreen(ScreenId::FullPlayer, false);
            return;
        }
    }
    screensGet(a.screen)->onTouch(a, x, y, kind == TD, kind == TM, kind == TU);
}

static void updateHeld(App& a) {
    int dx = a.heldDx, dy = a.heldDy;
    if (a.gc) {
        Sint16 ax = SDL_GameControllerGetAxis(a.gc, SDL_CONTROLLER_AXIS_LEFTX);
        Sint16 ay = SDL_GameControllerGetAxis(a.gc, SDL_CONTROLLER_AXIS_LEFTY);
        const Sint16 dz = 12000;
        if (ay < -dz) dy = -1;
        else if (ay > dz) dy = 1;
        else if (ax < -dz) dx = -1;
        else if (ax > dz) dx = 1;
    }
    bool active = (dx != 0 || dy != 0);
    if (!active) {
        a.heldRepeated = false;
        a.heldWasActive = false;
        return;
    }
    Uint32 now = SDL_GetTicks();
    if (!a.heldWasActive) {
        // fresh engagement (stick or key) — start the repeat timer now
        a.heldStart = now;
        a.heldRepeated = false;
        a.heldWasActive = true;
    }
    Uint32 interval = a.heldRepeated ? 110 : 350;
    if (now - a.heldStart >= interval) {
        a.heldStart = now;
        a.heldRepeated = true;
        doAction(a, dy < 0 ? Action::Up
                   : dy > 0 ? Action::Down
                   : dx < 0 ? Action::Left : Action::Right);
    }
}

static void popUtf8(std::string& s) {
    if (s.empty()) return;
    s.pop_back();
    while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
}

static void finishText(App& a, bool ok) {
    a.textInput = false;
    SDL_StopTextInput();
    if (ok) {
        TextAction act = a.textAction;
        a.textAction = TextAction::None;
        executeTextResult(a, act, a.textBuf);
    }
    a.textAction = TextAction::None;
}

static void handleEvents(App& a) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                a.quitting = true;
                break;
            case SDL_TEXTINPUT:
                if (a.textInput && a.textBuf.size() < 60) a.textBuf += ev.text.text;
                break;
            case SDL_KEYDOWN:
                if (ev.key.repeat) break;
                if (a.textInput) {
                    SDL_Keycode k = ev.key.keysym.sym;
                    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) finishText(a, true);
                    else if (k == SDLK_ESCAPE) finishText(a, false);
                    else if (k == SDLK_BACKSPACE) popUtf8(a.textBuf);
                    break;
                }
                if (ev.key.keysym.sym == SDLK_SPACE) {
                    if (a.player.loaded()) a.player.togglePause();
                    break;
                }
                doAction(a, mapKey(ev.key.keysym.sym));
                switch (ev.key.keysym.sym) {
                    case SDLK_UP: a.heldDy = -1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    case SDLK_DOWN: a.heldDy = 1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    case SDLK_LEFT: a.heldDx = -1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    case SDLK_RIGHT: a.heldDx = 1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    default: break;
                }
                break;
            case SDL_KEYUP:
                switch (ev.key.keysym.sym) {
                    case SDLK_UP: a.heldDy = 0; break;
                    case SDLK_DOWN: a.heldDy = 0; break;
                    case SDLK_LEFT: a.heldDx = 0; break;
                    case SDLK_RIGHT: a.heldDx = 0; break;
                    default: break;
                }
                break;
            case SDL_CONTROLLERBUTTONDOWN:
                doAction(a, mapControllerButton(ev.cbutton.button));
                switch (ev.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_DPAD_UP: a.heldDy = -1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: a.heldDy = 1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: a.heldDx = -1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: a.heldDx = 1; a.heldStart = SDL_GetTicks(); a.heldRepeated = false; break;
                    default: break;
                }
                break;
            case SDL_CONTROLLERBUTTONUP:
                switch (ev.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_DPAD_UP: a.heldDy = 0; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: a.heldDy = 0; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: a.heldDx = 0; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: a.heldDx = 0; break;
                    default: break;
                }
                break;
            case SDL_FINGERDOWN: {
                int x = (int)(ev.tfinger.x * SCR_W);
                int y = (int)(ev.tfinger.y * SCR_H);
                doTouch(a, x, y, TD);
                break;
            }
            case SDL_FINGERMOTION: {
                int x = (int)(ev.tfinger.x * SCR_W);
                int y = (int)(ev.tfinger.y * SCR_H);
                doTouch(a, x, y, TM);
                break;
            }
            case SDL_FINGERUP: {
                int x = (int)(ev.tfinger.x * SCR_W);
                int y = (int)(ev.tfinger.y * SCR_H);
                doTouch(a, x, y, TU);
                break;
            }
            case SDL_MOUSEBUTTONDOWN: doTouch(a, ev.button.x, ev.button.y, TD); break;
            case SDL_MOUSEMOTION: doTouch(a, ev.motion.x, ev.motion.y, TM); break;
            case SDL_MOUSEBUTTONUP: doTouch(a, ev.button.x, ev.button.y, TU); break;
            case SDL_MOUSEWHEEL: {
                if (!a.chooseOpen && !a.confirmOpen && !a.textInput && !a.miniFocus)
                    doAction(a, ev.wheel.y > 0 ? Action::Up : Action::Down);
                break;
            }
            default:
                break;
        }
    }
}

// ------------------------------------------------------------------ init

#ifdef __VITA__
// When the BGM port is held, the system keeps the process running while the
// screen is off or the app is suspended (PS button) — background playback.
static bool g_bgmHeld = false;
#endif

static bool initApp(App& a, int argc, char** argv) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK |
                 SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    SDL_DisableScreenSaver();

#ifdef __VITA__
    // SoLoud's Vita backend outputs to the BGM port; acquiring it keeps the
    // process alive in the background (like the system music player).
    if (sceAppMgrAcquireBgmPort() >= 0) g_bgmHeld = true;
    else SDL_Log("Warning: failed to acquire the BGM port");
#endif
    Uint32 winFlags = SDL_WINDOW_SHOWN;
#ifndef __VITA__
    winFlags |= SDL_WINDOW_RESIZABLE;
#endif
    a.win = SDL_CreateWindow("Vita Music", SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, SCR_W, SCR_H, winFlags);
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
    SDL_RenderSetLogicalSize(a.ren, SCR_W, SCR_H);

    if (TTF_Init() != 0) {
        SDL_Log("TTF_Init failed: %s", SDL_GetError());
        return false;
    }
    int imgFlags = IMG_INIT_JPG | IMG_INIT_PNG;
    if ((IMG_Init(imgFlags) & imgFlags) != imgFlags) {
        SDL_Log("IMG_Init failed: %s", IMG_GetError());
        return false;
    }

    if (SDL_NumJoysticks() > 0) a.gc = SDL_GameControllerOpen(0);

    std::string fonts = assetDir() + "fonts/";
    a.fonts.small = TTF_OpenFont((fonts + "DejaVuSans.ttf").c_str(), 16);
    a.fonts.normal = TTF_OpenFont((fonts + "DejaVuSans.ttf").c_str(), 21);
    a.fonts.bold = TTF_OpenFont((fonts + "DejaVuSans-Bold.ttf").c_str(), 23);
    a.fonts.big = TTF_OpenFont((fonts + "DejaVuSans-Bold.ttf").c_str(), 36);
    if (!a.fonts.small || !a.fonts.normal || !a.fonts.bold || !a.fonts.big) {
        SDL_Log("Failed to load fonts from %s", fonts.c_str());
        return false;
    }

    a.thumbs.init(a.ren);

    if (!a.player.init()) SDL_Log("Warning: audio init failed");

    std::string pref = a.prefDir();
    ensureDir(pref);
    ensureDir(pref + "playlists");
    ensureDir(pref + "covers");
    a.playlists.init(pref + "playlists");

    // diagnostics log (visible on the device via VitaShell)
    g_logFile = std::fopen((pref + "log.txt").c_str(), "ab");
    SDL_LogSetOutputFunction(logToFile, nullptr);
    SDL_Log("===== VitaMusic %s =====", "0.2.6");

    // scan root
    if (argc > 1) a.scanRoot = argv[1];
#ifdef __VITA__
    else a.scanRoot = dirExists("ux0:/music") ? "ux0:/music" : "ux0:";
#else
    else {
        const char* home = std::getenv("HOME");
        if (home) {
            std::string m = std::string(home) + "/Music";
            if (dirExists(m)) a.scanRoot = m;
        }
        if (a.scanRoot.empty()) a.scanRoot = ".";
    }
#endif
    return true;
}

static void renderScanFrame(App& a) {
    SDL_SetRenderDrawColor(a.ren, UI_BG.r, UI_BG.g, UI_BG.b, 255);
    SDL_RenderClear(a.ren);
    screensGet(ScreenId::Scan)->render(a);
    SDL_RenderPresent(a.ren);
    SDL_Event ev;
    while (SDL_PollEvent(&ev))
        if (ev.type == SDL_QUIT) a.quitting = true;
}

static void scanLibrary(App& a) {
    a.screen = ScreenId::Scan;
    a.scanFiles = 0;
    a.scanTracks = 0;

    std::vector<std::string> roots;
#ifdef __VITA__
    // Scan every partition that has a music folder (ux0: memory card,
    // uma0:/imc0: SD2Vita/internal, grw0: app storage).
    static const char* candidates[] = {"ux0:/music", "uma0:/music",
                                       "imc0:/music", "grw0:/music"};
    for (const char* c : candidates)
        if (dirExists(c)) roots.push_back(c);
    if (roots.empty() && dirExists("ux0:")) roots.push_back("ux0:");
#else
    roots.push_back(a.scanRoot);
#endif

    for (const std::string& r : roots)
        SDL_Log("scan root: %s", r.c_str());

    a.library.scan(roots, a.prefDir() + "covers", [&](int f, int t) {
        a.scanFiles = f;
        a.scanTracks = t;
        renderScanFrame(a);
    });
    a.scanDone = true;
    SDL_Log("scan done: %d files, %d tracks, %d artists, %d albums",
            a.scanFiles, (int)a.library.tracks.size(),
            (int)a.library.artists.size(), (int)a.library.albums.size());
}

// ------------------------------------------------------------------ render

static void renderTextInput(App& a) {
    SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a.ren, 0, 0, 0, 150);
    SDL_Rect dim = {0, 0, SCR_W, SCR_H};
    SDL_RenderFillRect(a.ren, &dim);
    SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_NONE);

    SDL_Rect panel = {230, 180, 500, 180};
    SDL_SetRenderDrawColor(a.ren, UI_PANEL.r, UI_PANEL.g, UI_PANEL.b, 255);
    SDL_RenderFillRect(a.ren, &panel);
    SDL_SetRenderDrawColor(a.ren, 70, 72, 82, 255);
    SDL_RenderDrawRect(a.ren, &panel);
    uiDrawTextCentered(a.ren, a.fonts.bold, a.textTitle, SCR_W / 2, panel.y + 30,
                       UI_TEXT);
    std::string txt = a.textBuf + "_";
    uiDrawTextCentered(a.ren, a.fonts.normal, txt, SCR_W / 2, panel.y + 90, UI_TEXT);
    uiDrawTextCentered(a.ren, a.fonts.small, "Enter — OK · Esc — отмена",
                       SCR_W / 2, panel.y + 140, UI_DIM);
}

static void render(App& a) {
    SDL_SetRenderDrawColor(a.ren, UI_BG.r, UI_BG.g, UI_BG.b, 255);
    SDL_RenderClear(a.ren);

    screensGet(a.screen)->render(a);
    if (a.screen != ScreenId::FullPlayer && a.screen != ScreenId::Scan)
        screensRenderMiniPlayer(a);

    if (a.chooseOpen) screensRenderChoose(a);
    if (a.confirmOpen) screensRenderConfirm(a);
#ifndef __VITA__
    if (a.textInput) renderTextInput(a);
#endif
    SDL_RenderPresent(a.ren);
}

static void shutdownApp(App& a) {
#ifdef __VITA__
    if (g_bgmHeld) {
        sceAppMgrReleaseBgmPort();
        g_bgmHeld = false;
    }
#endif
    SDL_Log("shutdown");
    if (g_logFile) {
        std::fclose(g_logFile);
        g_logFile = nullptr;
    }
    a.thumbs.clear();
    if (a.coverMem) SDL_DestroyTexture(a.coverMem);
    a.player.shutdown();
    if (a.fonts.small) TTF_CloseFont(a.fonts.small);
    if (a.fonts.normal) TTF_CloseFont(a.fonts.normal);
    if (a.fonts.bold) TTF_CloseFont(a.fonts.bold);
    if (a.fonts.big) TTF_CloseFont(a.fonts.big);
    TTF_Quit();
    IMG_Quit();
    if (a.gc) SDL_GameControllerClose(a.gc);
    if (a.ren) SDL_DestroyRenderer(a.ren);
    if (a.win) SDL_DestroyWindow(a.win);
    SDL_Quit();
}

// -------------------------------------------------------------------- main

int main(int argc, char** argv) {
    App a;
    if (!initApp(a, argc, argv)) return 1;

    scanLibrary(a);
    if (a.quitting) return 0;
    a.openScreen(ScreenId::Library, false);

    while (!a.quitting) {
        handleEvents(a);
        updateHeld(a);
        a.player.update();

        if (a.player.ended()) a.nextTrack();

        render(a);
        SDL_Delay(16);
    }

    shutdownApp(a);
    return 0;
}
