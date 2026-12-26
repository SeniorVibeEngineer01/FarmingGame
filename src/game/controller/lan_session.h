#pragma once
#include <SDL3/SDL.h>
#include <memory>
#include <string>

class SceneManager;
struct GameSettings;

// Two people share one camera and one authoritative simulation. Only the host
// reads a village save. The guest receives the game's viewport and sends orders.
class LanSession {
public:
    enum State { Closed, Listening, Waiting, Request, Playing, Failed };
    LanSession();
    ~LanSession();
    State state() const;
    std::string address() const;
    bool host(unsigned short port=37241);
    bool join(const std::string& address);
    void approve();
    void poll(SceneManager* game, int width, int height);
    bool combatMusic() const;
    void publish(SDL_Renderer* renderer,bool combat);
    void display(SDL_Renderer* renderer, int width, int height);
    void control(const SDL_Event& event, int width, int height, const GameSettings& settings);
private:
    struct Link;
    std::unique_ptr<Link> link;
};
