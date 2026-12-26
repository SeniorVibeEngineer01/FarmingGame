#include "game/audio/game_music.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

static void check(bool ok,const char* why) {
    if (!ok) {
        std::fprintf(stderr,"%s: %s\n",why,SDL_GetError());
        std::exit(1);
    }
}

int main(int argc,char** argv) {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
    check(SDL_Init(SDL_INIT_AUDIO),"Initialize headless audio");
    GameSettings settings;
    settings.volume={50,40,0};
    check(settings.musicVolume()==.2f,"Master and music multiply independently of effects");
    settings.volume[0]=0;
    check(settings.musicVolume()==0,"Master mute");
    settings.volume={100,0,100};
    check(settings.musicVolume()==0,"Music mute");
    {
        GameMusic device;
        check(device.start(settings),"Open a real SDL playback stream on the dummy driver");
        settings.volume[1]=100;
        device.update(true,settings);
        SDL_Delay(80);
    }

    {
        MusicMix village,battle,live;
        check(village.load() && battle.load() && live.load(),"Both 64-second arrangements are packaged and aligned");
        constexpr int rate=MusicMix::rate;
        constexpr int samples=2*rate;
        std::vector<Sint16> quiet(17*samples),loud(quiet.size()),actual(quiet.size());
        village.render(quiet,false,1);
        battle.render(loud,true,1);
        const auto play=[&](int from,int to,bool combat) {
            live.render(std::span(actual).subspan(from,to-from),combat,1);
        };
        // Order just after a beat, release after combat. No scene restart at either end.
        play(0,4*samples+100,false);
        play(4*samples+100,10*samples,true);
        play(10*samples,17*samples,false);
        const auto matches=[&](const auto& reference,int begin,int end) {
            return std::equal(actual.begin()+begin,actual.begin()+end,reference.begin()+begin);
        };
        check(matches(quiet,0,4*samples+samples/4),"Wait until the next eighth note");
        check(!matches(quiet,5*samples,6*samples) && !matches(loud,5*samples,6*samples),
              "Crossfade instead of switching in a single sample");
        check(matches(loud,6*samples,13*samples) && !matches(quiet,6*samples,10*samples),
              "Battle plays in phase and holds through short pauses");
        check(matches(quiet,15*samples,17*samples),"Return to the same point in the village score");
        check(std::all_of(actual.begin(),actual.end(),[](int v){return std::abs(v)<32767;}),
              "No clipping across the transition");
        if (argc==2) {
            std::ofstream out(argv[1],std::ios::binary);
            out.write(reinterpret_cast<const char*>(actual.data()),actual.size()*sizeof(Sint16));
            check(out.good(),"Write the optional stereo listening sample");
        }

        // Continue through the seam, including a return to battle during a fade.
        std::vector<Sint16> part(samples);
        for (int second=17;second<65;++second) {
            village.render(part,false,1);
            live.render(std::span(actual).first(samples),
                        second==18 || second==23,1);
            if (second==64) {
                check(std::equal(part.begin()+2400,part.end(),quiet.begin()+2400),
                      "The song wraps at exactly 32 bars");
                check(matches(part,0,samples),"Re-entering combat does not shift the playback clock");
            }
        }
        live.render(part,false,0);
        check(std::all_of(part.begin()+2400,part.end(),[](Sint16 v){return v==0;}),"Mute ramps to digital silence");
    }
    SDL_Quit();
}
