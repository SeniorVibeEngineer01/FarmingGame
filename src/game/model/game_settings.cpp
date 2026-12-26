#include "game_settings.h"
#include "game/i18n/language.h"
#include <algorithm>
#include <fstream>

GameSettings::Shortcut GameSettings::shortcut(SDL_Scancode code) const {
    return Shortcut(std::find(shortcuts.begin(),shortcuts.end(),code)-shortcuts.begin());
}

bool GameSettings::bind(int slot,SDL_Scancode code) {
    if (slot<0 || slot>=int(camera.size()+shortcuts.size()) ||
        code<SDL_SCANCODE_A || code>SDL_SCANCODE_0) return false;
    auto& target=slot<int(camera.size()) ? camera[slot] : shortcuts[slot-camera.size()];
    // Swap across both rows, so no action is lost or triggered twice.
    for (auto& key:camera) if (key==code) key=target;
    for (auto& key:shortcuts) if (key==code) key=target;
    target=code;
    return true;
}

bool GameSettings::load(const std::filesystem::path& directory) {
    if (directory.empty()) return false;
    std::ifstream in(directory/"settings.txt");
    std::string version;
    GameSettings loaded;
    int qualityIndex;
    if (!(in>>version>>qualityIndex>>loaded.fps) ||
        (version!="SETTINGS1" && version!="SETTINGS2" && version!="SETTINGS3") ||
        qualityIndex<Economy || qualityIndex>High ||
        (loaded.fps!=30 && loaded.fps!=60 && loaded.fps!=120 && loaded.fps!=0)) return false;
    loaded.quality=static_cast<Quality>(qualityIndex);
    for (auto& level:loaded.volume)
        if (!(in>>level) || level<0 || level>100) return false;
    std::array<bool,SDL_SCANCODE_0+1> used{};
    const auto readKey=[&](SDL_Scancode& key,bool stored) {
        int value=key;
        if (stored && !(in>>value)) return false;
        if (value<SDL_SCANCODE_A || value>SDL_SCANCODE_0 || used[value]) return false;
        used[value]=true;
        key=static_cast<SDL_Scancode>(value);
        return true;
    };
    for (auto& key:loaded.camera) if (!readKey(key,true)) return false;
    for (auto& key:loaded.shortcuts) if (!readKey(key,version!="SETTINGS1")) return false;
    if (version=="SETTINGS3") {
        std::string code;
        if (!(in>>code)) return false;
        loaded.language=i18n::supported(code);
    }
    if (!(in>>std::ws).eof()) return false;
    *this=loaded;
    return true;
}

bool GameSettings::save(const std::filesystem::path& directory) const {
    if (directory.empty()) return false;
    const auto temp=directory/"settings.tmp";
    std::ofstream out(temp);
    out<<"SETTINGS3 "<<quality<<' '<<fps;
    for (auto level:volume) out<<' '<<level;
    for (auto code:camera) out<<' '<<int(code);
    for (auto code:shortcuts) out<<' '<<int(code);
    out<<' '<<i18n::supported(language)<<'\n';
    out.close();
    if (!out) return false;
    std::error_code error;
    std::filesystem::rename(temp,directory/"settings.txt",error);
    return !error;
}
