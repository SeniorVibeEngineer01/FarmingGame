#include "game_music.h"
#include "game/core/consts.h"
#include <algorithm>
#include <array>
#include <cmath>

bool MusicMix::load() {
    const auto read=[](const char* path,Buffer& track) {
        SDL_AudioSpec format{};
        Uint8* data=nullptr;
        Uint32 bytes=0;
        if (!SDL_LoadWAV(getAssetPath(path).c_str(),&format,&data,&bytes)) return false;
        track.reset(data);
        if (format.format!=SDL_AUDIO_S16LE || format.freq!=rate || format.channels!=2 ||
            bytes!=frames*2*sizeof(Sint16)) return SDL_SetError("Invalid soundtrack format or length in %s",path);
        return true;
    };
    return read("assets/morgentau.wav",village) && read("assets/glutwacht.wav",battle);
}

void MusicMix::render(std::span<Sint16> stereo,bool fighting,float volume) {
    constexpr int fade=4*beat;
    for (std::size_t i=0;i+1<stereo.size();i+=2) {
        // Start on an eighth note. Bridge pauses between blows, then release
        // over a full bar. A new attack reverses the fade from its current gain.
        if (fighting) hold=6*beat;
        if (cursor%(beat/2)==0) attack=hold>0;
        if (hold>0 && !fighting) --hold;
        blend=std::clamp(blend+(attack?2:-1),0,fade);
        gain+=std::clamp(volume-gain,-1.f/1200,1.f/1200);
        const float t=float(blend)/fade;
        const float smooth=t*t*(3-2*t);
        // Equal-power blend with headroom for the shared melodic accents.
        const float calm=.64f*std::sqrt(1-smooth);
        const float action=.89f*std::sqrt(smooth);
        for (int ch=0;ch<2;++ch) {
            const auto offset=(cursor*2+ch)*sizeof(Sint16);
            const auto sample=[offset](const Buffer& buffer) {
                Sint16 value;
                SDL_memcpy(&value,buffer.get()+offset,sizeof(value));
                return static_cast<Sint16>(SDL_Swap16LE(static_cast<Uint16>(value)));
            };
            const float value=gain*(calm*sample(village)+action*sample(battle));
            stereo[i+ch]=static_cast<Sint16>(std::clamp(value,-32768.f,32767.f));
        }
        if (++cursor==frames) cursor=0;
    }
}

bool GameMusic::start(const GameSettings& settings) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO) || !mix.load()) return false;
    update(false,settings);
    const SDL_AudioSpec format{SDL_AUDIO_S16,2,MusicMix::rate};
    device.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&format,supply,this));
    return device && SDL_ResumeAudioStreamDevice(device.get());
}

void GameMusic::update(bool fighting,const GameSettings& settings) {
    combat.store(fighting,std::memory_order_relaxed);
    volume.store(settings.musicVolume(),std::memory_order_relaxed);
}

void SDLCALL GameMusic::supply(void* self,SDL_AudioStream* stream,int requested,int) {
    auto& music=*static_cast<GameMusic*>(self);
    std::array<Sint16,1024> samples;
    while (requested>0) {
        const int count=std::min(512,1+(requested-1)/4);
        music.mix.render(std::span(samples).first(2*count),music.combat.load(std::memory_order_relaxed),
                         music.volume.load(std::memory_order_relaxed));
        if (!SDL_PutAudioStreamData(stream,samples.data(),count*4)) return;
        requested-=count*4;
    }
}
