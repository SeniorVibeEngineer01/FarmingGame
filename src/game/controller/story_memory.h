#pragma once
#include "engine/view/character_animation.h"
#include "game/model/story_trial.h"
#include "game/view/strategy_atlas.h"

// Staged memories use the same actors and attack clips as the village.
class StoryMemory {
    SDL_Renderer* renderer;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> art,press,shaft;
    CharacterAnimation hero;
    StrategySprites::Atlas marshal,bee,golem;
    float clock=0,contact=.8f;
public:
    StoryTrial trial;
    explicit StoryMemory(SDL_Renderer* renderer);
    void begin(const FourthBeat& tale,bool importing);
    bool update(double dt,const FourthBeat& tale);
    void draw(SDL_FRect box,const FourthBeat& tale);
};
