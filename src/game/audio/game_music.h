#pragma once

#include <SDL3/SDL.h>
#include <atomic>
#include <memory>
#include <span>
#include "game/model/game_settings.h"

// The two arrangements share the same 32 bars. Read both at the same sample
// position even when only one is audible, including across the loop boundary.
class MusicMix {
public:
    static constexpr int rate=24000;
    static constexpr int frames=64*rate;
    static constexpr int beat=rate/2; // 120 BPM

    bool load();
    void render(std::span<Sint16> stereo,bool fighting,float volume);

private:
    using Buffer=std::unique_ptr<Uint8,decltype(&SDL_free)>;
    Buffer village{nullptr,SDL_free},battle{nullptr,SDL_free};
    int cursor=0,hold=0,blend=0;
    bool attack=false;
    float gain=0;
};

class GameMusic {
public:
    bool start(const GameSettings& settings);
    void update(bool fighting,const GameSettings& settings);

private:
    // Only the audio thread touches the mixer after playback starts.
    MusicMix mix;
    std::atomic<bool> combat{false};
    std::atomic<float> volume{0};
    static void SDLCALL supply(void* self,SDL_AudioStream* stream,int requested,int);
    std::unique_ptr<SDL_AudioStream,decltype(&SDL_DestroyAudioStream)> device{nullptr,SDL_DestroyAudioStream};
};
