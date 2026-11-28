#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include <string>

// ---------------------------------------------------------------- fonts

struct UiFonts {
    TTF_Font* small = nullptr;  // 16
    TTF_Font* normal = nullptr; // 21
    TTF_Font* bold = nullptr;   // 23
    TTF_Font* big = nullptr;    // 36 bold
};

// ------------------------------------------------------------------ text

SDL_Texture* uiMakeText(SDL_Renderer* ren, TTF_Font* f, const std::string& s, SDL_Color c);
int uiTextWidth(TTF_Font* f, const std::string& s);
std::string uiTruncate(TTF_Font* f, const std::string& s, int maxW);
void uiDrawText(SDL_Renderer* ren, TTF_Font* f, const std::string& s,
                int x, int y, SDL_Color c);
void uiDrawTextCentered(SDL_Renderer* ren, TTF_Font* f, const std::string& s,
                        int cx, int cy, SDL_Color c);
std::string uiFmtTime(double sec);

// Ring cache of rendered list-row textures.
class TextRowCache {
public:
    SDL_Texture* find(int index, bool selected) const;
    void insert(int index, bool selected, SDL_Texture* tex);
    void clear();

private:
    struct Slot {
        int index = -1;
        bool selected = false;
        SDL_Texture* tex = nullptr;
    };
    static const int N = 64;
    Slot slots[N];
    int next = 0;
};

// Ring cache of cover textures scaled to a requested size.
class ThumbCache {
public:
    void init(SDL_Renderer* ren);
    void clear();
    SDL_Texture* get(const std::string& path, int w, int h);

private:
    SDL_Renderer* ren = nullptr;
    struct Slot {
        std::string path;
        int w = 0, h = 0;
        SDL_Texture* tex = nullptr;
    };
    static const int N = 48;
    Slot slots[N];
    int next = 0;
};

// -------------------------------------------------------------- geometry

inline SDL_Rect uiRect(int x, int y, int w, int h) {
    SDL_Rect r = {x, y, w, h};
    return r;
}

bool uiInRect(int x, int y, const SDL_Rect& r);

// -------------------------------------------------------------- controls

void uiDrawButton(SDL_Renderer* ren, const UiFonts& f, const SDL_Rect& r,
                  const std::string& label, SDL_Color text, bool focused);

// -------------------------------------------------------------- files

bool uiFileExists(const std::string& path);
// Looks for cover.jpg/cover.png/folder.jpg or <basename>.jpg near the track.
std::string uiFindCoverFile(const std::string& audioPath);
// Copies a file. Returns false on failure.
bool uiCopyFile(const std::string& from, const std::string& to);

// --------------------------------------------------------------- colors

extern const SDL_Color UI_BG;
extern const SDL_Color UI_PANEL;
extern const SDL_Color UI_SEL;
extern const SDL_Color UI_ACCENT;
extern const SDL_Color UI_TEXT;
extern const SDL_Color UI_DIM;
extern const SDL_Color UI_TRACK;
