#pragma once

#include "game/model/game_settings.h"
#include <memory>
#include <vector>

// The title screen has its own camera. It never advances a playable region.
class Sunrise {
public:
    explicit Sunrise(SDL_Renderer* renderer, unsigned seed=0);
    ~Sunrise();
    void render(SDL_Renderer* renderer,int width,int height,double time,GameSettings::Quality quality);
private:
    struct Animation;
    std::unique_ptr<Animation> animation;
    struct Ripple { int x,y; float glint; };
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::vector<Uint32> pixels,reflection;
    std::vector<Ripple> river;
    int lastFrame=-1;
};
