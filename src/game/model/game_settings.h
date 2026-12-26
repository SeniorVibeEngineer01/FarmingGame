#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <string>

struct GameSettings {
    enum Quality { Economy, Balanced, High };
    // This order also identifies the five village commands on the LAN.
    enum Shortcut { Build, Barracks, Village, Trade, Map, ShortcutCount };
    std::string language="de";
    Quality quality=High;
    int fps=60;
    std::array<int,3> volume{80,60,80}; // Master, music, effects
    float musicVolume() const { return (volume[0]*volume[1])/10000.f; }
    std::array<SDL_Scancode,4> camera{SDL_SCANCODE_W,SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D};

    std::array<SDL_Scancode,ShortcutCount> shortcuts{
        SDL_SCANCODE_B,SDL_SCANCODE_K,SDL_SCANCODE_G,SDL_SCANCODE_J,SDL_SCANCODE_M};

    static const char* keyName(SDL_Scancode code) {
        return SDL_GetKeyName(SDL_GetKeyFromScancode(code,SDL_KMOD_NONE,false));
    }
    Shortcut shortcut(SDL_Scancode code) const;
    bool bind(int slot,SDL_Scancode code);
    bool load(const std::filesystem::path& directory);
    bool save(const std::filesystem::path& directory) const;
};
