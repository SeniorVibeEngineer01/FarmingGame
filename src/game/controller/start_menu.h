#pragma once
#include "scene_manager.h"
#include "lan_session.h"
#include "game/view/sunrise.h"
#include <optional>
#include <vector>

class StartMenu final : public Scene {
public:
    StartMenu(SDL_Renderer*,SceneManager&);
    ~StartMenu() override;
    bool combatMusic() const override { return game ? game->combatMusic() : lan && lan->combatMusic(); }
    bool loading() const override { return game && game->loading(); }
    bool handlesEscape() const override;
    void handleEvent(SDL_Event&) override;
    void update(double dt) override;
    void render(double fps) override;
private:
    enum Page { Home, Multiplayer, Settings, Direct, Lobby };
    enum Action { Solo, Multi, Story, Options, Demo1, Demo2, Demo3, Host, Join, Address, Connect,
                  Accept, Back, Graphics, Language, Rate, Master, Music, Effects, Up, Left, Down, Right,
                  Build, Barracks, Village, Trade, Map, Reset };
    struct Item {
        Action action;
        SDL_FRect bounds;
        std::string label;
        bool isSlider() const { return action>=Master && action<=Effects; }
    };
    SDL_Renderer* renderer;
    SceneManager& owner;
    std::unique_ptr<SceneManager> game;
    std::unique_ptr<LanSession> lan;
    using Texture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    Texture art,logo;
    Sunrise landscape;
    Page page=Home;
    int focus=0, binding=-1;
    struct Drag { int index; bool touch; SDL_FingerID finger; };
    std::optional<Drag> slider;
    double clock=0;
    std::string status, address;
    void change(Page next);
    void leave();
    void start(const char* profile,unsigned seed,bool followStory=false);
    std::vector<Item> items() const;
    void activate(Action action, int step=1);
    void backdrop(int w,int h);
};
