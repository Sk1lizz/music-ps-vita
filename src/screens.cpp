#include "screens.h"

#include <SDL2/SDL_image.h>

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "tags.h"
#include "ui.h"

// ------------------------------------------------------------- small utils

namespace {

const int GRID_COLS = 3;
const int CELL_W = 300;
const int COVER = 280;
const int CELL_H = 332;

SDL_Rect tabLibRect() { return uiRect(190, 0, 200, TAB_H); }
SDL_Rect tabPlRect() { return uiRect(580, 0, 200, TAB_H); }

std::string plural(int n, const char* one, const char* few, const char* many) {
    int d10 = n % 10, d100 = n % 100;
    if (d10 == 1 && d100 != 11) return std::to_string(n) + " " + one;
    if (d10 >= 2 && d10 <= 4 && (d100 < 12 || d100 > 14))
        return std::to_string(n) + " " + few;
    return std::to_string(n) + " " + many;
}

void drawListRow(SDL_Renderer* ren, const UiFonts& f, int y, int rowH,
                 const std::string& text, const std::string& sub,
                 SDL_Color textCol, bool selected) {
    if (selected) {
        SDL_Rect r = {8, y + 1, SCR_W - 16, rowH - 2};
        SDL_SetRenderDrawColor(ren, UI_SEL.r, UI_SEL.g, UI_SEL.b, 255);
        SDL_RenderFillRect(ren, &r);
        SDL_Rect bar = {8, y + 1, 4, rowH - 2};
        SDL_SetRenderDrawColor(ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
        SDL_RenderFillRect(ren, &bar);
    }
    uiDrawText(ren, f.normal, text, 22, y + 2, textCol);
    if (!sub.empty()) uiDrawText(ren, f.small, sub, 22, y + 26, UI_DIM);
}

void adjustScroll(int index, int visible, int& scroll) {
    if (index < scroll) scroll = index;
    if (index >= scroll + visible) scroll = index - visible + 1;
    if (scroll < 0) scroll = 0;
}

void beginContentClip(SDL_Renderer* ren) {
    SDL_Rect r = {0, TAB_H, SCR_W, MINI_Y - TAB_H};
    SDL_RenderSetClipRect(ren, &r);
}

void endClip(SDL_Renderer* ren) {
    SDL_RenderSetClipRect(ren, nullptr);
}

void drawTabs(SDL_Renderer* ren, const UiFonts& f, bool libActive, bool focusLib,
              bool focusPl) {
    uiDrawTextCentered(ren, f.bold, "Медиатека", 300, 16, libActive ? UI_TEXT : UI_DIM);
    uiDrawTextCentered(ren, f.bold, "Плейлисты", 660, 16, libActive ? UI_DIM : UI_TEXT);
    SDL_SetRenderDrawColor(ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
    SDL_Rect line;
    if (libActive) line = {225, 48, 150, 3};
    else line = {585, 48, 150, 3};
    SDL_RenderFillRect(ren, &line);
}

// Cover drawn fit into a rect (texture may be any size).
void drawCoverFit(SDL_Renderer* ren, SDL_Texture* t, const SDL_Rect& dst) {
    if (!t) return;
    int cw, ch;
    SDL_QueryTexture(t, nullptr, nullptr, &cw, &ch);
    if (cw <= 0 || ch <= 0) return;
    double s = std::min((double)dst.w / cw, (double)dst.h / ch);
    int dw = (int)(cw * s), dh = (int)(ch * s);
    SDL_Rect r = {dst.x + (dst.w - dw) / 2, dst.y + (dst.h - dh) / 2, dw, dh};
    SDL_RenderCopy(ren, t, nullptr, &r);
}

// Cover texture for the currently playing track at a given size.
SDL_Texture* currentCoverTex(App& a, int w, int h) {
    if (!a.currentCoverPath.empty()) return a.thumbs.get(a.currentCoverPath, w, h);
    return a.coverMem;
}

void drawCoverBox(SDL_Renderer* ren, const UiFonts& f, App& a,
                  const std::string& coverPath, const SDL_Rect& dst) {
    SDL_Texture* t = coverPath.empty() ? nullptr : a.thumbs.get(coverPath, dst.w, dst.h);
    if (t) {
        drawCoverFit(ren, t, dst);
    } else {
        SDL_SetRenderDrawColor(ren, 38, 40, 48, 255);
        SDL_RenderFillRect(ren, &dst);
        uiDrawTextCentered(ren, f.big, "♪", dst.x + dst.w / 2, dst.y + dst.h / 2, UI_DIM);
    }
    SDL_SetRenderDrawColor(ren, 70, 72, 82, 255);
    SDL_RenderDrawRect(ren, &dst);
}

// Playlist cover path: own cover, or the first track's album cover.
std::string playlistCoverFor(App& a, const Playlist& p) {
    if (!p.coverPath.empty()) return p.coverPath;
    if (p.tracks.empty()) return "";
    const std::string& trackPath = p.tracks[0];
    auto it = a.coverMemo.find(trackPath);
    if (it != a.coverMemo.end()) return it->second;
    std::string result;
    const LibraryTrack* t = a.library.findByPath(trackPath);
    if (t) {
        for (size_t i = 0; i < a.library.tracks.size(); ++i) {
            if (a.library.tracks[i].path == trackPath) {
                int aid = a.library.albumForTrack((int)i);
                if (aid >= 0) result = a.library.albums[aid].coverPath;
                break;
            }
        }
    } else {
        result = uiFindCoverFile(trackPath);
    }
    a.coverMemo[trackPath] = result;
    return result;
}

std::vector<std::string> albumPaths(App& a) {
    std::vector<std::string> out;
    if (a.currentAlbum < 0 || a.currentAlbum >= (int)a.library.albums.size())
        return out;
    for (int t : a.library.albums[a.currentAlbum].tracks)
        out.push_back(a.library.tracks[t].path);
    return out;
}

std::string trackLabel(App& a, int trackId, int index) {
    const LibraryTrack& t = a.library.tracks[trackId];
    char num[16];
    int n = t.trackNo > 0 ? t.trackNo : index + 1;
    std::snprintf(num, sizeof num, "%02d", n);
    return std::string(num) + ". " + t.title;
}

} // namespace

// ============================================================ LibraryScreen

class LibraryScreen : public Screen {
public:
    int focus = 4; // 0=tab lib, 1=tab pl, 2=play all, 3=shuffle, 4=list
    int index = 0;
    int scroll = 0;
    TextRowCache cache;
    unsigned epoch = 0; // trackEpoch the cache was built for

    void enter(App&) override {
        focus = 4;
        index = 0;
        scroll = 0;
        cache.clear();
    }

    bool onDpad(App& a, int dx, int dy) override {
        if (focus == 4) {
            int n = (int)a.library.artists.size();
            if (n == 0) return false;
            if (dy < 0 && index > 0) index--;
            else if (dy < 0 && index == 0) focus = 2;
            else if (dy > 0 && index < n - 1) index++;
            else if (dy > 0 && index == n - 1) return true;
        } else {
            if (dy > 0) focus = 4;
            else if (dx != 0) {
                focus += dx;
                if (focus < 0) focus = 3;
                if (focus > 3) focus = 0;
            }
        }
        return false;
    }

    void onCross(App& a) override {
        switch (focus) {
            case 0: break; // already on Медиатека
            case 1: a.openScreen(ScreenId::Playlists, false); break;
            case 2: a.startQueue(a.library.allTracksInOrder(), 0, false); break;
            case 3: a.startQueue(a.library.allTracksInOrder(), 0, true); break;
            case 4:
                if (index < (int)a.library.artists.size()) {
                    a.currentArtist = index;
                    a.openScreen(ScreenId::Albums, true);
                }
                break;
        }
    }

    void onTouch(App& a, int x, int y, bool down, bool, bool) override {
        if (!down) return;
        if (uiInRect(x, y, tabLibRect())) return;
        if (uiInRect(x, y, tabPlRect())) {
            a.openScreen(ScreenId::Playlists, false);
            return;
        }
        SDL_Rect bAll = {16, 64, 456, 36}, bShuf = {488, 64, 456, 36};
        if (uiInRect(x, y, bAll)) {
            a.startQueue(a.library.allTracksInOrder(), 0, false);
            return;
        }
        if (uiInRect(x, y, bShuf)) {
            a.startQueue(a.library.allTracksInOrder(), 0, true);
            return;
        }
        if (y < 108 || y >= MINI_Y) return;
        int row = (y - 108) / 44 + scroll;
        if (row >= 0 && row < (int)a.library.artists.size()) {
            a.currentArtist = row;
            a.openScreen(ScreenId::Albums, true);
        }
    }

    void render(App& a) override {
        // current-track highlight is baked into the cached row textures —
        // drop them when the playing track changes
        if (epoch != a.trackEpoch) {
            cache.clear();
            epoch = a.trackEpoch;
        }
        drawTabs(a.ren, a.fonts, true, focus == 0, focus == 1);

        {
            std::string cnt = plural((int)a.library.tracks.size(), "трек", "трека", "треков");
            int w = uiTextWidth(a.fonts.small, cnt);
            uiDrawText(a.ren, a.fonts.small, cnt, SCR_W - 12 - w, 38, UI_DIM);
        }

        if (a.library.artists.empty()) {
            uiDrawTextCentered(a.ren, a.fonts.normal,
                               "Музыка не найдена. Закинь MP3 в ux0:/music",
                               SCR_W / 2, 220, UI_DIM);
            uiDrawTextCentered(a.ren, a.fonts.small,
                               "SD2Vita: папка uma0:/music",
                               SCR_W / 2, 256, UI_DIM);
            return;
        }

        SDL_Rect bAll = {16, 64, 456, 36}, bShuf = {488, 64, 456, 36};
        uiDrawButton(a.ren, a.fonts, bAll, "▶ Воспроизвести всё", UI_TEXT, focus == 2);
        uiDrawButton(a.ren, a.fonts, bShuf, "⇄ Вперемешку", UI_TEXT, focus == 3);

        beginContentClip(a.ren);
        const auto& arts = a.library.artists;
        int visible = (MINI_Y - 108) / 44;
        adjustScroll(index, visible, scroll);
        for (int v = 0; v < visible; ++v) {
            int i = scroll + v;
            if (i >= (int)arts.size()) break;
            bool sel = (focus == 4 && i == index);
            SDL_Texture* t = cache.find(i, sel);
            if (!t) {
                t = uiMakeText(a.ren, a.fonts.normal,
                               uiTruncate(a.fonts.normal, arts[i].name, 860), UI_TEXT);
                cache.insert(i, sel, t);
            }
            int y = 108 + v * 44;
            if (sel) {
                SDL_Rect r = {8, y + 1, SCR_W - 16, 42};
                SDL_SetRenderDrawColor(a.ren, UI_SEL.r, UI_SEL.g, UI_SEL.b, 255);
                SDL_RenderFillRect(a.ren, &r);
                SDL_Rect bar = {8, y + 1, 4, 42};
                SDL_SetRenderDrawColor(a.ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
                SDL_RenderFillRect(a.ren, &bar);
            }
            if (t) {
                int tw, th;
                SDL_QueryTexture(t, nullptr, nullptr, &tw, &th);
                SDL_Rect r = {22, y + 2, tw, th};
                SDL_RenderCopy(a.ren, t, nullptr, &r);
            }
            uiDrawText(a.ren, a.fonts.small,
                       plural((int)arts[i].albums.size(), "альбом", "альбома", "альбомов"),
                       22, y + 26, UI_DIM);
        }
        endClip(a.ren);
    }
};

// ============================================================ AlbumsScreen

class AlbumsScreen : public Screen {
public:
    int gridIdx = 0;
    int scrollRow = 0;

    void enter(App&) override {
        gridIdx = 0;
        scrollRow = 0;
    }

    bool onDpad(App& a, int dx, int dy) override {
        const auto& albs = a.library.artists[a.currentArtist].albums;
        int n = (int)albs.size();
        if (n == 0) return false;
        int idx = gridIdx;
        if (dx < 0 && idx % GRID_COLS > 0) idx--;
        if (dx > 0 && idx % GRID_COLS < GRID_COLS - 1 && idx + 1 < n) idx++;
        if (dy < 0 && idx >= GRID_COLS) idx -= GRID_COLS;
        if (dy > 0 && idx + GRID_COLS < n) idx += GRID_COLS;
        else if (dy > 0 && idx + GRID_COLS >= n) return true;
        gridIdx = idx;
        return false;
    }

    void onCross(App& a) override {
        const auto& albs = a.library.artists[a.currentArtist].albums;
        if (gridIdx >= 0 && gridIdx < (int)albs.size()) {
            a.currentAlbum = albs[gridIdx];
            a.openScreen(ScreenId::Album, true);
        }
    }

    void onBack(App& a) override { a.goBack(); }

    void onTouch(App& a, int x, int y, bool down, bool, bool) override {
        if (!down) return;
        SDL_Rect back = {8, 8, 56, 40};
        if (uiInRect(x, y, back)) {
            a.goBack();
            return;
        }
        if (y < TAB_H || y >= MINI_Y) return;
        int col = x / CELL_W;
        if (col >= GRID_COLS) col = GRID_COLS - 1;
        int row = (y - TAB_H) / CELL_H + scrollRow;
        int idx = row * GRID_COLS + col;
        const auto& albs = a.library.artists[a.currentArtist].albums;
        if (idx >= 0 && idx < (int)albs.size()) {
            a.currentAlbum = albs[idx];
            a.openScreen(ScreenId::Album, true);
        }
    }

    void render(App& a) override {
        // header
        uiDrawText(a.ren, a.fonts.bold, "<", 16, 6, UI_TEXT);
        const LibraryArtist& ar = a.library.artists[a.currentArtist];
        uiDrawText(a.ren, a.fonts.bold,
                   uiTruncate(a.fonts.bold, ar.name, 800), 84, 8, UI_TEXT);
        uiDrawText(a.ren, a.fonts.small,
                   plural((int)ar.albums.size(), "альбом", "альбома", "альбомов"),
                   84, 34, UI_DIM);

        beginContentClip(a.ren);
        const auto& albs = ar.albums;
        int visibleRows = (MINI_Y - TAB_H) / CELL_H + 1;
        int rows = ((int)albs.size() + GRID_COLS - 1) / GRID_COLS;
        int selRow = gridIdx / GRID_COLS;
        if (selRow < scrollRow) scrollRow = selRow;
        if (selRow >= scrollRow + visibleRows - 1) scrollRow = selRow - (visibleRows - 1);
        if (scrollRow < 0) scrollRow = 0;

        for (int r = scrollRow; r < rows && r < scrollRow + visibleRows; ++r) {
            for (int c = 0; c < GRID_COLS; ++c) {
                int i = r * GRID_COLS + c;
                if (i >= (int)albs.size()) break;
                const LibraryAlbum& al = a.library.albums[albs[i]];
                int cx = c * CELL_W, cy = TAB_H + (r - scrollRow) * CELL_H;
                SDL_Rect cov = {cx + 10, cy + 6, COVER, COVER};
                drawCoverBox(a.ren, a.fonts, a, al.coverPath, cov);
                if (i == gridIdx) {
                    SDL_SetRenderDrawColor(a.ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
                    SDL_Rect br = {cx + 6, cy, CELL_W - 12, CELL_H - 6};
                    SDL_RenderDrawRect(a.ren, &br);
                }
                uiDrawTextCentered(a.ren, a.fonts.normal,
                                   uiTruncate(a.fonts.normal, al.name, COVER),
                                   cx + CELL_W / 2, cy + COVER + 10, UI_TEXT);
                uiDrawTextCentered(a.ren, a.fonts.small,
                                   plural((int)al.tracks.size(), "трек", "трека", "треков"),
                                   cx + CELL_W / 2, cy + COVER + 33, UI_DIM);
            }
        }
        endClip(a.ren);
    }
};

// ============================================================== AlbumScreen

class AlbumScreen : public Screen {
public:
    int focus = 4; // 0=play, 1=shuffle, 2=add to playlist, 4=list
    int index = 0;
    int scroll = 0;
    TextRowCache cache;

    void enter(App&) override {
        focus = 4;
        index = 0;
        scroll = 0;
        cache.clear();
    }

    const LibraryAlbum* album(App& a) const {
        if (a.currentAlbum < 0 || a.currentAlbum >= (int)a.library.albums.size())
            return nullptr;
        return &a.library.albums[a.currentAlbum];
    }

    bool onDpad(App& a, int dx, int dy) override {
        const LibraryAlbum* al = album(a);
        if (!al) return false;
        int n = (int)al->tracks.size();
        if (focus == 4) {
            if (dy < 0 && index > 0) index--;
            else if (dy < 0 && index == 0) focus = 0;
            else if (dy > 0 && index < n - 1) index++;
            else if (dy > 0 && index == n - 1) return true;
        } else {
            if (dy > 0) focus = 4;
            else if (dx != 0) {
                focus += dx;
                if (focus < 0) focus = 2;
                if (focus > 2) focus = 0;
            }
        }
        return false;
    }

    void onCross(App& a) override {
        const LibraryAlbum* al = album(a);
        if (!al) return;
        auto paths = albumPaths(a);
        switch (focus) {
            case 0: a.startQueue(paths, 0, false); break;
            case 1: a.startQueue(paths, 0, true); break;
            case 2: a.pendingAdd = paths; a.chooseOpen = true; a.chooseIndex = 0; break;
            case 4:
                if (index < (int)al->tracks.size()) a.startQueue(paths, index, false);
                break;
        }
    }

    void onSquare(App& a) override {
        const LibraryAlbum* al = album(a);
        if (!al || focus != 4) return;
        if (index < (int)al->tracks.size()) {
            a.pendingAdd = {a.library.tracks[al->tracks[index]].path};
            a.chooseOpen = true;
            a.chooseIndex = 0;
        }
    }

    void onBack(App& a) override { a.goBack(); }

    void onTouch(App& a, int x, int y, bool down, bool, bool) override {
        if (!down) return;
        SDL_Rect back = {8, 8, 56, 40};
        if (uiInRect(x, y, back)) {
            a.goBack();
            return;
        }
        const LibraryAlbum* al = album(a);
        if (!al) return;
        SDL_Rect bPlay = {16, 64, 300, 36}, bShuf = {328, 64, 300, 36},
                 bAdd = {640, 64, 300, 36};
        if (uiInRect(x, y, bPlay)) { a.startQueue(albumPaths(a), 0, false); return; }
        if (uiInRect(x, y, bShuf)) { a.startQueue(albumPaths(a), 0, true); return; }
        if (uiInRect(x, y, bAdd)) {
            a.pendingAdd = albumPaths(a);
            a.chooseOpen = true;
            a.chooseIndex = 0;
            return;
        }
        if (y < 108 || y >= MINI_Y) return;
        int row = (y - 108) / 40 + scroll;
        if (row >= 0 && row < (int)al->tracks.size())
            a.startQueue(albumPaths(a), row, false);
    }

    void render(App& a) override {
        const LibraryAlbum* al = album(a);
        if (!al) return;
        uiDrawText(a.ren, a.fonts.bold, "<", 16, 6, UI_TEXT);
        uiDrawText(a.ren, a.fonts.bold,
                   uiTruncate(a.fonts.bold, al->name, 760), 84, 4, UI_TEXT);
        uiDrawText(a.ren, a.fonts.small,
                   uiTruncate(a.fonts.small, al->artist, 760), 84, 32, UI_DIM);

        SDL_Rect bPlay = {16, 64, 300, 36}, bShuf = {328, 64, 300, 36},
                 bAdd = {640, 64, 300, 36};
        uiDrawButton(a.ren, a.fonts, bPlay, "▶ Играть", UI_TEXT, focus == 0);
        uiDrawButton(a.ren, a.fonts, bShuf, "⇄ Микс", UI_TEXT, focus == 1);
        uiDrawButton(a.ren, a.fonts, bAdd, "+ В плейлист", UI_TEXT, focus == 2);

        beginContentClip(a.ren);
        int n = (int)al->tracks.size();
        int visible = (MINI_Y - 108) / 40;
        adjustScroll(index, visible, scroll);
        for (int v = 0; v < visible; ++v) {
            int i = scroll + v;
            if (i >= n) break;
            int trackId = al->tracks[i];
            const LibraryTrack& t = a.library.tracks[trackId];
            bool sel = (focus == 4 && i == index);
            int y = 108 + v * 40;
            SDL_Color col = UI_TEXT;
            if (!a.currentPath.empty() && t.path == a.currentPath) col = UI_ACCENT;
            drawListRow(a.ren, a.fonts, y, 40, trackLabel(a, trackId, i),
                        t.genre.empty() ? "" : uiTruncate(a.fonts.small, t.genre, 860),
                        col, sel);
        }
        endClip(a.ren);
    }
};

// ========================================================= PlaylistsScreen

class PlaylistsScreen : public Screen {
public:
    int focus = 4; // 0=tab lib, 1=tab pl, 2=new, 4=grid
    int gridIdx = 0;
    int scrollRow = 0;

    void enter(App&) override {
        focus = 4;
        gridIdx = 0;
        scrollRow = 0;
    }

    bool onDpad(App& a, int dx, int dy) override {
        int n = (int)a.playlists.all().size();
        if (focus == 4) {
            if (n == 0) {
                if (dy > 0) focus = 2;
                return false;
            }
            int idx = gridIdx;
            if (dx < 0 && idx % GRID_COLS > 0) idx--;
            if (dx > 0 && idx % GRID_COLS < GRID_COLS - 1 && idx + 1 < n) idx++;
            if (dy < 0 && idx >= GRID_COLS) idx -= GRID_COLS;
            if (dy > 0 && idx + GRID_COLS < n) idx += GRID_COLS;
            else if (dy > 0 && idx + GRID_COLS >= n) return true;
            gridIdx = idx;
        } else {
            if (dy > 0) focus = 4;
            else if (dx != 0) {
                focus += dx;
                if (focus < 0) focus = 2;
                if (focus > 2) focus = 0;
            }
        }
        return false;
    }

    void onCross(App& a) override {
        switch (focus) {
            case 0: a.openScreen(ScreenId::Library, false); break;
            case 1: break;
            case 2: {
                a.textTitle = "Название плейлиста";
                a.textBuf.clear();
                a.textAction = TextAction::NewPlaylist;
                requestText(a);
                break;
            }
            case 4: {
                int n = (int)a.playlists.all().size();
                if (gridIdx >= 0 && gridIdx < n) {
                    a.currentPlaylist = gridIdx;
                    a.openScreen(ScreenId::Playlist, true);
                }
                break;
            }
        }
    }

    void onSquare(App& a) override {
        int n = (int)a.playlists.all().size();
        if (focus == 4 && gridIdx >= 0 && gridIdx < n) {
            a.textTitle = "Название плейлиста";
            a.textBuf = a.playlists.all()[gridIdx].name;
            a.textAction = TextAction::RenamePlaylist;
            a.currentPlaylist = gridIdx;
            requestText(a);
        }
    }

    void onTouch(App& a, int x, int y, bool down, bool, bool) override {
        if (!down) return;
        if (uiInRect(x, y, tabLibRect())) {
            a.openScreen(ScreenId::Library, false);
            return;
        }
        if (uiInRect(x, y, tabPlRect())) return;
        SDL_Rect bNew = {868, 10, 80, 36};
        if (uiInRect(x, y, bNew)) {
            a.textTitle = "Название плейлиста";
            a.textBuf.clear();
            a.textAction = TextAction::NewPlaylist;
            requestText(a);
            return;
        }
        if (y < TAB_H || y >= MINI_Y) return;
        int col = x / CELL_W;
        if (col >= GRID_COLS) col = GRID_COLS - 1;
        int row = (y - TAB_H) / CELL_H + scrollRow;
        int idx = row * GRID_COLS + col;
        if (idx >= 0 && idx < (int)a.playlists.all().size()) {
            a.currentPlaylist = idx;
            a.openScreen(ScreenId::Playlist, true);
        }
    }

    void render(App& a) override {
        drawTabs(a.ren, a.fonts, false, focus == 0, focus == 1);
        SDL_Rect bNew = {868, 10, 80, 36};
        uiDrawButton(a.ren, a.fonts, bNew, "+", UI_TEXT, focus == 2);

        if (a.playlists.all().empty()) {
            uiDrawTextCentered(a.ren, a.fonts.normal,
                               "Плейлистов пока нет — нажмите «+»",
                               SCR_W / 2, 260, UI_DIM);
            return;
        }

        beginContentClip(a.ren);
        int n = (int)a.playlists.all().size();
        int visibleRows = (MINI_Y - TAB_H) / CELL_H + 1;
        int rows = (n + GRID_COLS - 1) / GRID_COLS;
        int selRow = gridIdx / GRID_COLS;
        if (selRow < scrollRow) scrollRow = selRow;
        if (selRow >= scrollRow + visibleRows - 1) scrollRow = selRow - (visibleRows - 1);
        if (scrollRow < 0) scrollRow = 0;

        for (int r = scrollRow; r < rows && r < scrollRow + visibleRows; ++r) {
            for (int c = 0; c < GRID_COLS; ++c) {
                int i = r * GRID_COLS + c;
                if (i >= n) break;
                const Playlist& p = a.playlists.all()[i];
                int cx = c * CELL_W, cy = TAB_H + (r - scrollRow) * CELL_H;
                SDL_Rect cov = {cx + 10, cy + 6, COVER, COVER};
                drawCoverBox(a.ren, a.fonts, a, playlistCoverFor(a, p), cov);
                if (i == gridIdx) {
                    SDL_SetRenderDrawColor(a.ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
                    SDL_Rect br = {cx + 6, cy, CELL_W - 12, CELL_H - 6};
                    SDL_RenderDrawRect(a.ren, &br);
                }
                uiDrawTextCentered(a.ren, a.fonts.normal,
                                   uiTruncate(a.fonts.normal, p.name, COVER),
                                   cx + CELL_W / 2, cy + COVER + 10, UI_TEXT);
                uiDrawTextCentered(a.ren, a.fonts.small,
                                   plural((int)p.tracks.size(), "трек", "трека", "треков"),
                                   cx + CELL_W / 2, cy + COVER + 33, UI_DIM);
            }
        }
        endClip(a.ren);
    }
};

// ========================================================== PlaylistScreen

class PlaylistScreen : public Screen {
public:
    int focus = 5; // 0=play, 1=shuffle, 2=cover, 3=rename, 4=delete, 5=list
    int index = 0;
    int scroll = 0;
    TextRowCache cache;

    void enter(App&) override {
        focus = 5;
        index = 0;
        scroll = 0;
        cache.clear();
    }

    Playlist* pl(App& a) {
        int i = a.currentPlaylist;
        if (i < 0 || i >= (int)a.playlists.all().size()) return nullptr;
        return &a.playlists.all()[i];
    }

    bool onDpad(App& a, int dx, int dy) override {
        Playlist* p = pl(a);
        if (!p) return false;
        int n = (int)p->tracks.size();
        if (focus == 5) {
            if (dy < 0 && index > 0) index--;
            else if (dy < 0 && index == 0) focus = 0;
            else if (dy > 0 && index < n - 1) index++;
            else if (dy > 0 && index == n - 1) return true;
        } else {
            if (dy > 0) focus = 5;
            else if (dx != 0) {
                focus += dx;
                if (focus < 0) focus = 4;
                if (focus > 4) focus = 0;
            }
        }
        return false;
    }

    void onCross(App& a) override {
        Playlist* p = pl(a);
        if (!p) return;
        switch (focus) {
            case 0: a.startQueue(p->tracks, 0, false); break;
            case 1: a.startQueue(p->tracks, 0, true); break;
            case 2:
                a.coverForPlaylist = a.currentPlaylist;
                a.openScreen(ScreenId::ImagePicker, true);
                break;
            case 3: {
                a.textTitle = "Название плейлиста";
                a.textBuf = p->name;
                a.textAction = TextAction::RenamePlaylist;
                requestText(a);
                break;
            }
            case 4: {
                a.confirmMsg = "Удалить плейлист «" + p->name + "»?";
                a.confirmYesFocus = true;
                a.confirmOpen = true;
                break;
            }
            case 5:
                if (index < (int)p->tracks.size()) a.startQueue(p->tracks, index, false);
                break;
        }
    }

    void onSquare(App& a) override {
        Playlist* p = pl(a);
        if (!p || focus != 5) return;
        if (index >= 0 && index < (int)p->tracks.size()) {
            a.playlists.removeTrack(*p, p->tracks[index]);
            if (index >= (int)p->tracks.size() && index > 0) index--;
        }
    }

    void onBack(App& a) override { a.goBack(); }

    void onTouch(App& a, int x, int y, bool down, bool, bool) override {
        if (!down) return;
        Playlist* p = pl(a);
        if (!p) return;
        SDL_Rect back = {8, 8, 56, 40};
        if (uiInRect(x, y, back)) {
            a.goBack();
            return;
        }
        SDL_Rect btns[5] = {{16, 64, 174, 36}, {202, 64, 174, 36}, {388, 64, 174, 36},
                            {574, 64, 174, 36}, {760, 64, 174, 36}};
        for (int i = 0; i < 5; ++i) {
            if (uiInRect(x, y, btns[i])) {
                focus = i;
                onCross(a);
                return;
            }
        }
        if (y < 108 || y >= MINI_Y) return;
        int row = (y - 108) / 40 + scroll;
        if (row >= 0 && row < (int)p->tracks.size())
            a.startQueue(p->tracks, row, false);
    }

    void render(App& a) override {
        Playlist* p = pl(a);
        if (!p) return;
        uiDrawText(a.ren, a.fonts.bold, "<", 16, 6, UI_TEXT);
        uiDrawText(a.ren, a.fonts.bold,
                   uiTruncate(a.fonts.bold, p->name, 760), 84, 4, UI_TEXT);
        uiDrawText(a.ren, a.fonts.small,
                   plural((int)p->tracks.size(), "трек", "трека", "треков"),
                   84, 32, UI_DIM);

        static const char* labels[5] = {"▶ Играть", "⇄ Микс", "Обложка", "Имя", "Удалить"};
        SDL_Rect btns[5] = {{16, 64, 174, 36}, {202, 64, 174, 36}, {388, 64, 174, 36},
                            {574, 64, 174, 36}, {760, 64, 174, 36}};
        for (int i = 0; i < 5; ++i)
            uiDrawButton(a.ren, a.fonts, btns[i], labels[i], UI_TEXT, focus == i);

        beginContentClip(a.ren);
        int n = (int)p->tracks.size();
        if (n == 0) {
            uiDrawTextCentered(a.ren, a.fonts.normal,
                               "Пусто — добавьте треки из медиатеки (кнопка □)",
                               SCR_W / 2, 300, UI_DIM);
        }
        int visible = (MINI_Y - 108) / 40;
        adjustScroll(index, visible, scroll);
        for (int v = 0; v < visible; ++v) {
            int i = scroll + v;
            if (i >= n) break;
            const std::string& path = p->tracks[i];
            std::string title = baseNameNoExt(path);
            std::string sub;
            SDL_Color col = UI_TEXT;
            const LibraryTrack* t = a.library.findByPath(path);
            if (t) {
                title = t->title;
                sub = t->artist + " · " + t->album;
                if (path == a.currentPath) col = UI_ACCENT;
            } else if (path == a.currentPath) {
                col = UI_ACCENT;
            }
            drawListRow(a.ren, a.fonts, 108 + v * 40, 40,
                        uiTruncate(a.fonts.normal, title, 860),
                        uiTruncate(a.fonts.small, sub, 860), col,
                        focus == 5 && i == index);
        }
        endClip(a.ren);
    }
};

// ======================================================== FullPlayerScreen

class FullPlayerScreen : public Screen {
public:
    int focus = 1; // 0=prev, 1=play, 2=next

    static SDL_Rect bPrev() { return uiRect(368, 492, 64, 44); }
    static SDL_Rect bPlay() { return uiRect(448, 486, 64, 56); }
    static SDL_Rect bNext() { return uiRect(528, 492, 64, 44); }
    static SDL_Rect bar() { return uiRect(0, 450, SCR_W, 6); }
    static SDL_Rect barZone() { return uiRect(0, 420, SCR_W, 70); }

    void enter(App&) override { focus = 1; }

    bool onDpad(App& a, int dx, int dy) override {
        if (dy < 0) a.player.setVolume(a.player.volume() + 0.05f);
        if (dy > 0) a.player.setVolume(a.player.volume() - 0.05f);
        if (dx != 0) {
            focus += dx;
            if (focus < 0) focus = 2;
            if (focus > 2) focus = 0;
        }
        return false;
    }

    void onCross(App& a) override {
        if (focus == 0) a.prevTrack();
        else if (focus == 1) a.player.togglePause();
        else a.nextTrack();
    }

    void onBack(App& a) override { a.openScreen(a.prevScreen, false); }

    void onTouch(App& a, int x, int y, bool down, bool move, bool up) override {
        if (down) {
            if (uiInRect(x, y, bPrev())) { a.prevTrack(); return; }
            if (uiInRect(x, y, bPlay())) { a.player.togglePause(); return; }
            if (uiInRect(x, y, bNext())) { a.nextTrack(); return; }
            if (uiInRect(x, y, barZone()) && a.player.loaded() && a.player.length() > 0) {
                double frac = (double)x / SCR_W;
                a.player.seek(frac * a.player.length());
                a.seeking = true;
                return;
            }
        } else if (move && a.seeking && a.player.loaded() && a.player.length() > 0) {
            double frac = std::max(0.0, std::min(1.0, (double)x / SCR_W));
            a.player.seek(frac * a.player.length());
        } else if (up) {
            a.seeking = false;
        }
    }

    void render(App& a) override {
        // cover background
        SDL_Texture* cov = currentCoverTex(a, SCR_W, SCR_H);
        if (cov) {
            SDL_Rect full = {0, 0, SCR_W, SCR_H};
            drawCoverFit(a.ren, cov, full);
        } else {
            SDL_SetRenderDrawColor(a.ren, 30, 31, 37, 255);
            SDL_Rect full = {0, 0, SCR_W, SCR_H};
            SDL_RenderFillRect(a.ren, &full);
            uiDrawTextCentered(a.ren, a.fonts.big, "♪", SCR_W / 2, SCR_H / 2 - 60, UI_DIM);
        }
        // readability shading
        SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(a.ren, 0, 0, 0, 110);
        SDL_Rect top = {0, 0, SCR_W, 150}, bot = {0, 400, SCR_W, 144};
        SDL_RenderFillRect(a.ren, &top);
        SDL_RenderFillRect(a.ren, &bot);
        SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_NONE);

        // title / artist with shadow
        std::string title = a.currentMeta.title.empty() ? baseNameNoExt(a.currentPath) : a.currentMeta.title;
        if (a.currentPath.empty()) title = "—";
        uiDrawText(a.ren, a.fonts.big, uiTruncate(a.fonts.big, title, 900), 26, 22, UI_DIM);
        uiDrawText(a.ren, a.fonts.big, uiTruncate(a.fonts.big, title, 900), 24, 20, UI_TEXT);
        if (!a.currentMeta.artist.empty()) {
            uiDrawText(a.ren, a.fonts.normal,
                       uiTruncate(a.fonts.normal, a.currentMeta.artist, 900), 26, 76, UI_DIM);
            uiDrawText(a.ren, a.fonts.normal,
                       uiTruncate(a.fonts.normal, a.currentMeta.artist, 900), 24, 74, UI_TEXT);
        }
        if (a.shuffle) uiDrawText(a.ren, a.fonts.normal, "⇄", 900, 20, UI_ACCENT);

        // time bar
        SDL_SetRenderDrawColor(a.ren, 0, 0, 0, 180);
        SDL_Rect track = {0, 450, SCR_W, 6};
        SDL_RenderFillRect(a.ren, &track);
        if (a.player.loaded() && a.player.length() > 0) {
            double frac = std::max(0.0, std::min(1.0, a.player.position() / a.player.length()));
            SDL_Rect fill = {0, 450, (int)(SCR_W * frac), 6};
            SDL_SetRenderDrawColor(a.ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
            SDL_RenderFillRect(a.ren, &fill);
        }
        std::string t = uiFmtTime(a.player.position());
        if (a.player.loaded() && a.player.length() > 0)
            t += " / " + uiFmtTime(a.player.length());
        uiDrawText(a.ren, a.fonts.small, t, 24, 462, UI_TEXT);

        // buttons
        SDL_Rect prev = bPrev(), play = bPlay(), next = bNext();
        uiDrawButton(a.ren, a.fonts, prev, "◀◀", UI_TEXT, focus == 0);
        uiDrawButton(a.ren, a.fonts, play, a.player.playing() ? "▮▮" : "▶", UI_TEXT,
                     focus == 1);
        uiDrawButton(a.ren, a.fonts, next, "▶▶", UI_TEXT, focus == 2);
    }
};

// ======================================================== ImagePickerScreen

class ImagePickerScreen : public Screen {
public:
    struct Img {
        std::string name;
        std::string path;
        bool dir;

        Img() = default;
        Img(std::string n, std::string p, bool d)
            : name(std::move(n)), path(std::move(p)), dir(d) {}
    };
    std::string dir;
    std::vector<Img> items;
    int index = 0;
    int scroll = 0;
    TextRowCache cache;

    static bool isImage(const std::string& name) {
        std::string n = name;
        std::transform(n.begin(), n.end(), n.begin(), ::tolower);
        return n.size() > 4 &&
               (n.compare(n.size() - 4, 4, ".jpg") == 0 ||
                n.compare(n.size() - 4, 4, ".png") == 0 ||
                n.compare(n.size() - 5, 5, ".jpeg") == 0 ||
                n.compare(n.size() - 4, 4, ".bmp") == 0);
    }

    void load(App& a) {
        items.clear();
        DIR* d = opendir(dir.c_str());
        if (!d) return;
        struct dirent* de;
        std::vector<Img> dirs, imgs;
        while ((de = readdir(d)) != nullptr) {
            std::string name = de->d_name;
            if (name.empty() || name[0] == '.') continue;
            std::string full = dir + "/" + name;
            struct stat st;
            if (stat(full.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) dirs.push_back({name, full, true});
            else if (isImage(name)) imgs.push_back({name, full, false});
        }
        closedir(d);
        auto byName = [](const Img& x, const Img& y) {
            std::string a = x.name, b = y.name;
            std::transform(a.begin(), a.end(), a.begin(), ::tolower);
            std::transform(b.begin(), b.end(), b.begin(), ::tolower);
            return a < b;
        };
        std::sort(dirs.begin(), dirs.end(), byName);
        std::sort(imgs.begin(), imgs.end(), byName);
        if (dir.find('/') != std::string::npos) {
            std::string parent = dir.substr(0, dir.find_last_of('/'));
            if (parent.empty()) parent = "/";
            if (parent != dir) items.push_back({"..", parent, true});
        }
        items.insert(items.end(), dirs.begin(), dirs.end());
        items.insert(items.end(), imgs.begin(), imgs.end());
        index = 0;
        scroll = 0;
        cache.clear();
    }

    void enter(App& a) override {
#ifdef __VITA__
        dir = "ux0:";
#else
        const char* home = getenv("HOME");
        dir = home ? home : ".";
#endif
        load(a);
    }

    bool onDpad(App& a, int dx, int dy) override {
        (void)dx;
        int n = (int)items.size();
        if (dy < 0 && index > 0) index--;
        else if (dy > 0 && index < n - 1) index++;
        else if (dy > 0 && index == n - 1) return true;
        return false;
    }

    void onCross(App& a) override {
        if (index < 0 || index >= (int)items.size()) return;
        const Img& it = items[index];
        if (it.dir) {
            dir = it.path;
            load(a);
        } else {
            pick(a, it.path);
        }
    }

    void pick(App& a, const std::string& path) {
        if (a.coverForPlaylist >= 0 &&
            a.coverForPlaylist < (int)a.playlists.all().size()) {
            Playlist& p = a.playlists.all()[a.coverForPlaylist];
            a.playlists.setCover(p, path);
        }
        a.coverForPlaylist = -1;
        a.goBack();
    }

    void onBack(App& a) override { a.goBack(); }

    void onTouch(App& a, int x, int y, bool down, bool, bool) override {
        if (!down) return;
        SDL_Rect back = {8, 8, 56, 40};
        if (uiInRect(x, y, back)) {
            a.goBack();
            return;
        }
        if (y < 108 || y >= MINI_Y) return;
        int row = (y - 108) / 52 + scroll;
        if (row >= 0 && row < (int)items.size()) {
            const Img& it = items[row];
            if (it.dir) {
                dir = it.path;
                load(a);
            } else {
                pick(a, it.path);
            }
        }
    }

    void render(App& a) override {
        uiDrawText(a.ren, a.fonts.bold, "<", 16, 6, UI_TEXT);
        uiDrawText(a.ren, a.fonts.bold, "Выбор обложки", 84, 8, UI_TEXT);
        uiDrawText(a.ren, a.fonts.small, uiTruncate(a.fonts.small, dir, 760), 84, 34, UI_DIM);

        beginContentClip(a.ren);
        int n = (int)items.size();
        int visible = (MINI_Y - 108) / 52;
        adjustScroll(index, visible, scroll);
        for (int v = 0; v < visible; ++v) {
            int i = scroll + v;
            if (i >= n) break;
            const Img& it = items[i];
            int y = 108 + v * 52;
            bool sel = (i == index);
            if (sel) {
                SDL_Rect r = {8, y + 1, SCR_W - 16, 50};
                SDL_SetRenderDrawColor(a.ren, UI_SEL.r, UI_SEL.g, UI_SEL.b, 255);
                SDL_RenderFillRect(a.ren, &r);
            }
            if (it.dir) {
                uiDrawText(a.ren, a.fonts.normal,
                           uiTruncate(a.fonts.normal, it.name + "/", 860),
                           22, y + 12, sel ? UI_TEXT : UI_DIM);
            } else {
                SDL_Rect thumb = {14, y + 3, 44, 44};
                SDL_Texture* t = a.thumbs.get(it.path, 44, 44);
                if (t) {
                    SDL_Rect r = {14, y + 3, 44, 44};
                    SDL_RenderCopy(a.ren, t, nullptr, &r);
                } else {
                    SDL_SetRenderDrawColor(a.ren, 38, 40, 48, 255);
                    SDL_RenderFillRect(a.ren, &thumb);
                }
                uiDrawText(a.ren, a.fonts.normal,
                           uiTruncate(a.fonts.normal, it.name, 820),
                           70, y + 12, sel ? UI_TEXT : UI_DIM);
            }
        }
        endClip(a.ren);
    }
};

// ============================================================== ScanScreen

class ScanScreen : public Screen {
public:
    void render(App& a) override {
        uiDrawTextCentered(a.ren, a.fonts.bold, "Сканирование медиатеки…",
                           SCR_W / 2, 200, UI_TEXT);
        std::string s = std::to_string(a.scanFiles) + " файлов · " +
                        std::to_string(a.scanTracks) + " треков";
        uiDrawTextCentered(a.ren, a.fonts.normal, s, SCR_W / 2, 260, UI_DIM);

        SDL_Rect track = {280, 300, 400, 6};
        SDL_SetRenderDrawColor(a.ren, UI_TRACK.r, UI_TRACK.g, UI_TRACK.b, 255);
        SDL_RenderFillRect(a.ren, &track);
        int w = (SDL_GetTicks() / 6) % 400;
        SDL_Rect fill = {280, 300, w, 6};
        SDL_SetRenderDrawColor(a.ren, UI_ACCENT.r, UI_ACCENT.g, UI_ACCENT.b, 255);
        SDL_RenderFillRect(a.ren, &fill);
    }
};

// ------------------------------------------------------------- instances

static LibraryScreen sLibrary;
static AlbumsScreen sAlbums;
static AlbumScreen sAlbum;
static PlaylistsScreen sPlaylists;
static PlaylistScreen sPlaylist;
static FullPlayerScreen sFullPlayer;
static ImagePickerScreen sImagePicker;
static ScanScreen sScan;

Screen* screensGet(ScreenId id) {
    switch (id) {
        case ScreenId::Library: return &sLibrary;
        case ScreenId::Albums: return &sAlbums;
        case ScreenId::Album: return &sAlbum;
        case ScreenId::Playlists: return &sPlaylists;
        case ScreenId::Playlist: return &sPlaylist;
        case ScreenId::FullPlayer: return &sFullPlayer;
        case ScreenId::ImagePicker: return &sImagePicker;
        default: return &sScan;
    }
}

// ------------------------------------------------------------ mini player

void screensRenderMiniPlayer(App& a) {
    SDL_SetRenderDrawColor(a.ren, UI_PANEL.r, UI_PANEL.g, UI_PANEL.b, 255);
    SDL_Rect p = {0, MINI_Y, SCR_W, MINI_H};
    SDL_RenderFillRect(a.ren, &p);
    SDL_SetRenderDrawColor(a.ren, 60, 62, 72, 255);
    SDL_RenderDrawLine(a.ren, 0, MINI_Y, SCR_W, MINI_Y);

    SDL_Rect cov = {8, MINI_Y + 10, 56, 56};
    SDL_Texture* t = currentCoverTex(a, 56, 56);
    if (t) {
        SDL_Rect r = {8, MINI_Y + 10, 56, 56};
        drawCoverFit(a.ren, t, r);
    } else {
        SDL_SetRenderDrawColor(a.ren, 38, 40, 48, 255);
        SDL_RenderFillRect(a.ren, &cov);
        uiDrawTextCentered(a.ren, a.fonts.normal, "♪", cov.x + 28, cov.y + 24, UI_DIM);
    }
    SDL_SetRenderDrawColor(a.ren, 70, 72, 82, 255);
    SDL_RenderDrawRect(a.ren, &cov);

    std::string title = a.currentPath.empty()
                            ? "Ничего не играет"
                            : (a.currentMeta.title.empty() ? baseNameNoExt(a.currentPath)
                                                           : a.currentMeta.title);
    uiDrawText(a.ren, a.fonts.normal, uiTruncate(a.fonts.normal, title, 700), 76,
               MINI_Y + 8, UI_TEXT);
    std::string sub = uiFmtTime(a.player.position());
    if (a.player.loaded() && a.player.length() > 0)
        sub += " / " + uiFmtTime(a.player.length());
    if (!a.currentMeta.artist.empty())
        sub += " · " + uiTruncate(a.fonts.small, a.currentMeta.artist, 480);
    uiDrawText(a.ren, a.fonts.small, sub, 76, MINI_Y + 40, UI_DIM);

    SDL_Rect bPlay = {846, MINI_Y + 18, 48, 40};
    SDL_Rect bNext = {902, MINI_Y + 18, 48, 40};
    uiDrawButton(a.ren, a.fonts, bPlay, a.player.playing() ? "▮▮" : "▶", UI_TEXT,
                 a.miniFocus && !a.miniFocusBtn);
    uiDrawButton(a.ren, a.fonts, bNext, "▶▶", UI_TEXT,
                 a.miniFocus && a.miniFocusBtn);
}

// ---------------------------------------------------------------- dialogs

static SDL_Rect choosePanel() { return uiRect(230, 92, 500, 360); }
static SDL_Rect confirmPanel() { return uiRect(230, 200, 500, 170); }

SDL_Rect screensChoosePanelRect() { return choosePanel(); }
SDL_Rect screensConfirmYesRect() { return uiRect(320, 315, 120, 40); }
SDL_Rect screensConfirmNoRect() { return uiRect(520, 315, 120, 40); }
SDL_Rect screensMiniPlayRect() { return uiRect(846, MINI_Y + 18, 48, 40); }
SDL_Rect screensMiniNextRect() { return uiRect(902, MINI_Y + 18, 48, 40); }

// Row offset of the choose-playlist dialog so the selection stays visible.
int screensChooseScroll(App& a) {
    int n = (int)a.playlists.all().size();
    int rows = n + 2;
    const int visible = 6; // panel inner height / row height
    int scroll = a.chooseIndex - visible + 1;
    if (scroll < 0) scroll = 0;
    if (scroll > rows - visible) scroll = std::max(0, rows - visible);
    return scroll;
}

void screensRenderChoose(App& a) {
    SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a.ren, 0, 0, 0, 150);
    SDL_Rect dim = {0, 0, SCR_W, SCR_H};
    SDL_RenderFillRect(a.ren, &dim);
    SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_NONE);

    SDL_Rect panel = choosePanel();
    SDL_SetRenderDrawColor(a.ren, UI_PANEL.r, UI_PANEL.g, UI_PANEL.b, 255);
    SDL_RenderFillRect(a.ren, &panel);
    SDL_SetRenderDrawColor(a.ren, 70, 72, 82, 255);
    SDL_RenderDrawRect(a.ren, &panel);
    uiDrawTextCentered(a.ren, a.fonts.bold, "Добавить в плейлист",
                       panel.x + panel.w / 2, panel.y + 30, UI_TEXT);

    int n = (int)a.playlists.all().size();
    int rows = n + 2;
    int scroll = screensChooseScroll(a);
    int y0 = panel.y + 60;
    for (int i = scroll; i < rows && i < scroll + 6; ++i) {
        int y = y0 + (i - scroll) * 44;
        bool sel = (i == a.chooseIndex);
        if (sel) {
            SDL_Rect r = {panel.x + 10, y, panel.w - 20, 40};
            SDL_SetRenderDrawColor(a.ren, UI_SEL.r, UI_SEL.g, UI_SEL.b, 255);
            SDL_RenderFillRect(a.ren, &r);
        }
        std::string label;
        SDL_Color col = UI_TEXT;
        if (i < n) {
            const Playlist& p = a.playlists.all()[i];
            label = uiTruncate(a.fonts.normal, p.name, 380) + "  ·  " +
                    std::to_string(p.tracks.size());
            col = sel ? UI_TEXT : UI_DIM;
        } else if (i == n) {
            label = "+ Новый плейлист";
            col = UI_ACCENT;
        } else {
            label = "Отмена";
            col = UI_DIM;
        }
        uiDrawText(a.ren, a.fonts.normal, label, panel.x + 24, y + 8, col);
    }
}

void screensRenderConfirm(App& a) {
    SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a.ren, 0, 0, 0, 150);
    SDL_Rect dim = {0, 0, SCR_W, SCR_H};
    SDL_RenderFillRect(a.ren, &dim);
    SDL_SetRenderDrawBlendMode(a.ren, SDL_BLENDMODE_NONE);

    SDL_Rect panel = confirmPanel();
    SDL_SetRenderDrawColor(a.ren, UI_PANEL.r, UI_PANEL.g, UI_PANEL.b, 255);
    SDL_RenderFillRect(a.ren, &panel);
    SDL_SetRenderDrawColor(a.ren, 70, 72, 82, 255);
    SDL_RenderDrawRect(a.ren, &panel);
    uiDrawTextCentered(a.ren, a.fonts.normal,
                       uiTruncate(a.fonts.normal, a.confirmMsg, 460),
                       panel.x + panel.w / 2, panel.y + 44, UI_TEXT);
    uiDrawButton(a.ren, a.fonts, screensConfirmYesRect(), "Да", UI_TEXT,
                 a.confirmYesFocus);
    uiDrawButton(a.ren, a.fonts, screensConfirmNoRect(), "Нет", UI_TEXT,
                 !a.confirmYesFocus);
}
