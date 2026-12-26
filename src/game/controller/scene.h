#pragma once

#include <SDL3/SDL.h>

class Scene {
public:
    virtual ~Scene() = default;
    virtual bool combatMusic() const { return false; }
    virtual bool loading() const { return false; }
    virtual bool handlesEscape() const { return false; }
    virtual void handleEvent(SDL_Event& event) = 0;
    virtual void update(double dt) = 0;
    virtual void render(double fps) = 0;
};
