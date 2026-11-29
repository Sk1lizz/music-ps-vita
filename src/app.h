#pragma once

#include <SDL2/SDL.h>

#include <map>
#include <string>
#include <vector>

#include "library.h"
#include "player.h"
#include "playlists.h"
#include "ui.h"

class Screen;

// ---------------------------------------------------------------- layout

static const int SCR_W = 960;
static const int SCR_H = 544;
static const int TAB_H = 56;    // top bar (tabs or screen title)
static const int MINI_H = 76;   // mini player
static const int MINI_Y = SCR_H - MINI_H; // 468

// -------------------------------------------------------------- screens

enum class ScreenId {
    Library,   // artists list + "play all" buttons, tabs
    Albums,    // albums of the selected artist
    Album,     // tracks of the selected album
    Playlists, // playlist grid
    Playlist,  // tracks of the selected playlist
    FullPlayer,
    ImagePicker,
    Scan
};

enum class Action {
    None, Up, Down, Left, Right, Cross, Circle, Square, Triangle,
    L, R, Start, Select, Quit
};

// What to do after the text input (playlist name) finishes.
enum class TextAction { None, NewPlaylist, NewPlaylistAdd, RenamePlaylist };

struct App {
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_GameController* gc = nullptr;
    UiFonts fonts;
    ThumbCache thumbs;

    Player player;
    Library library;
    PlaylistManager playlists;

    // playback queue
    std::vector<std::string> baseQueue; // original order
    std::vector<std::string> queue;     // effective order (shuffled if needed)
    int queuePos = -1;
    bool shuffle = false;

    std::string currentPath;
    LibraryTrack currentMeta;      // known when the track is in the library
    std::string currentCoverPath;  // path-based cover (album cover / file)
    SDL_Texture* coverMem = nullptr; // embedded-cover fallback texture
    unsigned trackEpoch = 0;       // bumped on every track switch
    std::map<std::string, std::string> coverMemo; // track path -> cover path

    // navigation
    ScreenId screen = ScreenId::Scan;
    ScreenId prevScreen = ScreenId::Library; // FullPlayer return target
    std::vector<ScreenId> backStack;
    int currentArtist = -1;
    int currentAlbum = -1;
    int currentPlaylist = -1;

    // mini player focus
    bool miniFocus = false;
    bool miniFocusBtn = false; // false = play/pause, true = next

    // choose-playlist dialog
    bool chooseOpen = false;
    int chooseIndex = 0;
    std::vector<std::string> pendingAdd;

    // confirm dialog
    bool confirmOpen = false;
    std::string confirmMsg;
    bool confirmYesFocus = true;

    // text input (desktop SDL / Vita IME)
    bool textInput = false;
    std::string textBuf;
    std::string textTitle;
    TextAction textAction = TextAction::None;

    // image picker target
    int coverForPlaylist = -1;

    // scan state
    int scanFiles = 0;
    int scanTracks = 0;
    bool scanDone = false;
    std::string scanRoot;

    // touch seeking
    bool seeking = false;

    // held input auto-repeat
    int heldDx = 0;
    int heldDy = 0;
    Uint32 heldStart = 0;
    bool heldRepeated = false;
    bool heldWasActive = false;

    bool quitting = false;

    // ------------------------------------------------------------ helpers
    void openScreen(ScreenId id, bool pushBack);
    void goBack();
    void startQueue(const std::vector<std::string>& paths, int startIdx, bool shuf);
    void playAt(int idx);
    void nextTrack();
    void prevTrack();
    void toggleShuffle();
    void loadCoverForCurrent();
    std::string prefDir() const;
};
