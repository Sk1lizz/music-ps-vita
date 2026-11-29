#pragma once

#include "app.h"

// Base class for all screens. One instance per screen kind lives in
// screens.cpp; state is kept between visits.
class Screen {
public:
    virtual ~Screen() {}
    virtual void enter(App&) {}
    virtual void leave(App&) {}
    virtual void render(App&) = 0;
    // D-pad/stick navigation. Returns true when the cursor fell off the
    // bottom of the screen (the app then moves focus to the mini player).
    virtual bool onDpad(App&, int dx, int dy) { return false; }
    virtual void onCross(App&) {}
    virtual void onSquare(App&) {}
    virtual void onBack(App&) {}
    virtual void onTouch(App&, int x, int y, bool down, bool move, bool up) {}
};

// The single instance for a screen id (never null).
Screen* screensGet(ScreenId id);

// Mini player: drawn on every screen except FullPlayer and Scan.
void screensRenderMiniPlayer(App& a);

// Launches the platform text input (Vita IME dialog / desktop SDL text
// input). Executes App::textAction when done. Defined in main.cpp.
void requestText(App& a);

// Dialog geometry for touch handling in main.cpp.
SDL_Rect screensChoosePanelRect();
SDL_Rect screensConfirmYesRect();
SDL_Rect screensConfirmNoRect();
SDL_Rect screensMiniPlayRect();
SDL_Rect screensMiniNextRect();
void screensRenderChoose(App& a);
void screensRenderConfirm(App& a);
int screensChooseScroll(App& a);
