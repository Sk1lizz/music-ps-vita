#pragma once

#include <string>

#ifdef __VITA__
#include <soloud.h>
#include <soloud_wavstream.h>
#endif

enum class RepeatMode { Off, All, One };

// Cross-platform audio playback backend.
//   PS Vita:  SoLoud engine (built-in MP3/OGG/FLAC/WAV decoders, Vita audio out)
//   Desktop:  SDL2_mixer when available, otherwise a silent stub (UI testing)
class Player {
public:
    ~Player();

    bool init();
    void shutdown();

    // Loads a track and starts playing it. Returns false on failure.
    bool load(const std::string& path);

    void play();
    void pause();
    void togglePause();
    void stop();

    void seek(double seconds);
    void seekRelative(double seconds);

    // Call once per frame.
    void update();

    double position() const { return pos; }
    double length() const { return len; }
    bool playing() const { return isPlaying; }
    bool loaded() const { return isLoaded; }
    // One-shot: true exactly once when a playing track reaches its end.
    bool ended();

    void setVolume(float v); // 0.0 .. 1.0
    float volume() const { return vol; }

    RepeatMode repeat() const { return repeatMode; }
    void cycleRepeat();

private:
    bool ready = false; // backend initialized successfully
    bool isLoaded = false;
    bool isPlaying = false;
    bool reachedEnd = false;
    double pos = 0.0;
    double len = 0.0;
    float vol = 0.85f;
    RepeatMode repeatMode = RepeatMode::Off;
    std::string currentPath;

#ifdef __VITA__
    SoLoud::Soloud soloud;
    SoLoud::WavStream* stream = nullptr;
    unsigned int handle = 0;
#else
    void* music = nullptr; // Mix_Music* (opaque pointer, no SDL include needed here)
#endif
};
