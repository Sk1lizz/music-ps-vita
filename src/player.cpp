#include "player.h"

#include <algorithm>

#include <SDL2/SDL.h>

#ifdef __VITA__
#include <soloud.h>
#include <soloud_wavstream.h>
#elif defined(HAVE_SDL2_MIXER)
#include <SDL2/SDL_mixer.h>
#endif

Player::~Player() {
    shutdown();
}

bool Player::init() {
#ifdef __VITA__
    int rc = soloud.init(SoLoud::Soloud::CLIP_ROUNDOFF, SoLoud::Soloud::AUTO,
                         44100, 2048, 2);
    ready = (rc == SoLoud::SO_NO_ERROR);
    SDL_Log("audio: SoLoud init rc=%d", rc);
    return ready;
#elif defined(HAVE_SDL2_MIXER)
    ready = (Mix_OpenAudio(44100, AUDIO_S16SYS, 2, 2048) == 0);
    SDL_Log("audio: SDL2_mixer open %s", ready ? "ok" : "FAILED");
    return ready;
#else
    ready = true; // stub
    SDL_Log("audio: stub backend");
    return true;
#endif
}

void Player::shutdown() {
    stop();
#ifdef __VITA__
    soloud.deinit();
#elif defined(HAVE_SDL2_MIXER)
    Mix_CloseAudio();
#endif
}

bool Player::load(const std::string& path) {
    stop();
    currentPath = path;
    if (!ready) return false;

#ifdef __VITA__
    stream = new SoLoud::WavStream();
    int rc = stream->load(path.c_str());
    if (rc != SoLoud::SO_NO_ERROR) {
        SDL_Log("audio: WavStream load FAILED rc=%d: %s", rc, path.c_str());
        delete stream;
        stream = nullptr;
        currentPath.clear();
        return false;
    }
    handle = soloud.play(*stream, vol);
    if (!soloud.isValidVoiceHandle(handle)) {
        SDL_Log("audio: play() returned invalid handle: %s", path.c_str());
        delete stream;
        stream = nullptr;
        currentPath.clear();
        return false;
    }
    len = stream->getLength();
    if (len < 0) len = 0;
    SDL_Log("audio: playing %s (len %.1fs)", path.c_str(), len);
#elif defined(HAVE_SDL2_MIXER)
    music = Mix_LoadMUS(path.c_str());
    if (!music) {
        currentPath.clear();
        return false;
    }
    if (Mix_PlayMusic((Mix_Music*)music, 0) != 0) {
        Mix_FreeMusic((Mix_Music*)music);
        music = nullptr;
        currentPath.clear();
        return false;
    }
    double d = Mix_MusicDuration((Mix_Music*)music);
    len = d > 0 ? d : 0;
    Mix_VolumeMusic((int)(vol * MIX_MAX_VOLUME));
#else
    len = 0;
#endif

    pos = 0;
    reachedEnd = false;
    isPlaying = true;
    isLoaded = true;
    return true;
}

void Player::play() {
    if (!isLoaded || !ready) return;
#ifdef __VITA__
    if (!soloud.isValidVoiceHandle(handle)) {
        // The voice finished playing: restart the track from the beginning.
        if (!currentPath.empty()) {
            std::string p = currentPath;
            load(p);
        }
        return;
    }
    soloud.setPause(handle, false);
#elif defined(HAVE_SDL2_MIXER)
    Mix_Music* m = (Mix_Music*)music;
    if (!m) return;
    if (Mix_PlayingMusic()) Mix_ResumeMusic();
    else {
        Mix_RewindMusic();
        Mix_PlayMusic(m, 0);
    }
#endif
    isPlaying = true;
    reachedEnd = false;
}

void Player::pause() {
    if (!isLoaded || !isPlaying || !ready) return;
#ifdef __VITA__
    if (soloud.isValidVoiceHandle(handle)) soloud.setPause(handle, true);
#elif defined(HAVE_SDL2_MIXER)
    if (Mix_PlayingMusic()) Mix_PauseMusic();
#endif
    isPlaying = false;
}

void Player::togglePause() {
    if (isPlaying) pause();
    else play();
}

void Player::stop() {
#ifdef __VITA__
    if (stream) {
        soloud.stop(handle);
        handle = 0;
        delete stream;
        stream = nullptr;
    }
#elif defined(HAVE_SDL2_MIXER)
    if (music) {
        Mix_HaltMusic();
        Mix_FreeMusic((Mix_Music*)music);
        music = nullptr;
    }
#endif
    isLoaded = false;
    isPlaying = false;
    reachedEnd = false;
    pos = 0;
    len = 0;
    currentPath.clear();
}

void Player::seek(double seconds) {
    if (!isLoaded || !ready) return;
    double limit = len > 0 ? len - 0.1 : seconds;
    seconds = std::max(0.0, std::min(seconds, limit));
    pos = seconds;
    reachedEnd = false;
#ifdef __VITA__
    if (soloud.isValidVoiceHandle(handle)) soloud.seek(handle, seconds);
#elif defined(HAVE_SDL2_MIXER)
    if (music) Mix_SetMusicPosition(seconds);
#endif
}

void Player::seekRelative(double seconds) {
    seek(pos + seconds);
}

void Player::update() {
    if (!isLoaded || !ready) return;
#ifdef __VITA__
    if (soloud.isValidVoiceHandle(handle)) {
        pos = soloud.getStreamTime(handle);
        if (pos < 0) pos = 0;
        isPlaying = !soloud.getPause(handle);
    } else {
        if (isPlaying) reachedEnd = true;
        isPlaying = false;
        pos = len;
    }
#elif defined(HAVE_SDL2_MIXER)
    Mix_Music* m = (Mix_Music*)music;
    if (m && Mix_PlayingMusic()) {
        double p = Mix_GetMusicPosition(m);
        if (p >= 0) pos = p;
    } else if (m && isPlaying) {
        reachedEnd = true;
        isPlaying = false;
        pos = len;
    }
#else
    if (isPlaying) {
        pos += 0.016;
        if (len > 0 && pos >= len) {
            pos = len;
            reachedEnd = true;
            isPlaying = false;
        }
    }
#endif
}

bool Player::ended() {
    bool e = reachedEnd;
    reachedEnd = false;
    return e;
}

void Player::setVolume(float v) {
    vol = std::max(0.0f, std::min(1.0f, v));
    if (!ready) return;
#ifdef __VITA__
    if (isLoaded && soloud.isValidVoiceHandle(handle)) soloud.setVolume(handle, vol);
#elif defined(HAVE_SDL2_MIXER)
    Mix_VolumeMusic((int)(vol * MIX_MAX_VOLUME));
#endif
}

void Player::cycleRepeat() {
    repeatMode = static_cast<RepeatMode>((static_cast<int>(repeatMode) + 1) % 3);
}
