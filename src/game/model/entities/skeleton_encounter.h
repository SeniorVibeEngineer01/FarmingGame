#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <iosfwd>
#include <span>
#include <vector>
#include "engine/view/roster_timing.h"
#include "game/model/village_roster.h"

class Player;
class TileModel;
namespace StrategySprites { class Atlas; }

class SkeletonEncounter {
public:
    static constexpr int enemyMaxHealth = 5;
    static constexpr int playerMaxHealth = 5;
    static constexpr float strikeRange = 34.0f;
    static constexpr float towerRange = 125.0f;
    static float attackDuration(StrategyCampaign::Kind kind, int variant, bool enemy);
    static constexpr float stompDuration = RosterSprites::brummfels.clips[5].duration()/1000.0f;
    // The leading sole first touches the ground at frame 24 of the authored clip.
    static constexpr float stompContact = RosterSprites::brummfels.clips[5].ends[23]/(1000*stompDuration);

    struct Fighter {
        SDL_FPoint home{}, position{};
        StrategyCampaign::Kind kind = StrategyCampaign::Guard;
        int health = enemyMaxHealth;
        bool retreating = false, walking = false;
        SDL_FPoint heading{1,0};
        float strikeAnimation = 0;
        float cooldown = 0, hitFlash = 0, windup = 0, walkTime = 0, walkPhase = 0;
        SDL_FPoint shotTarget{};
        float shotTime = 0;
        float towerHitCooldown = 0;
        float buildingHalfWidth = 0;
        std::optional<std::size_t> victim = std::nullopt;
        int attackVariant = -1;
        TroopLook look = TroopLook::Standard;
        int base = 1;
        double idleSeconds = -1;
        int level = 1;

        bool raiding = false;
        int siegeTarget = -1; // -1 idle, 0 hall, 1+i wall, -2-i tower
        SDL_FPoint marchPoint{};
        float marchTime = 0;
        bool isBuilding() const { return buildingHalfWidth > 0; }
        int siegeDamage() const { return level+(isGolem()?4:0); }
        bool isGolem() const { return look == TroopLook::Brummfels; }
        static int structureHealth(StrategyCampaign::Kind kind, int level) {
            if (kind==StrategyCampaign::BuilderHut) return 8+healthBonus(level);
            if (kind==StrategyCampaign::Wall) return 10+4*(level-1);
            constexpr std::array buildingHealth{10, 7, 6, 8, 8};
            return buildingHealth[kind]+healthBonus(level);
        }
        int maxHealth() const {
            if (isBuilding()) return structureHealth(kind,level);
            const int initial = isGolem() ? 10 :
                                kind == StrategyCampaign::DarkMarshal ? 9 : enemyMaxHealth;
            return initial + healthBonus(level);
        }
    };

    struct Defender {
        SDL_FPoint position;
        int health, maxHealth;
        float hitCooldown = 0;
        int level = 1;

        static int startingHealth(StrategyCampaign::Kind kind) {
            return (StrategyCampaign::maxHealth(kind)+15)/16;
        }
        void setLevel(int next) { maxHealth += changeLevel(level,health,next); }
    };

    bool spawn(TileModel& terrain, SDL_FPoint start, StrategyCampaign::Kind kind = StrategyCampaign::Guard);

    void setPlayerSpawn(SDL_FPoint start) { playerSpawn = start; }
    void addFighter(SDL_FPoint position, StrategyCampaign::Kind kind,
                    TroopLook look = TroopLook::Standard, int base = 1) {
        enemies.push_back({position,position,kind});
        enemies.back().look = look;
        enemies.back().base = base;
        enemies.back().health = enemies.back().maxHealth();
    }
    void addBuilding(SDL_FPoint position, StrategyCampaign::Kind kind, float halfWidth, int base = 1) {
        addFighter(position, kind, TroopLook::Standard, base);
        auto& building = enemies.back();
        building.buildingHalfWidth = halfWidth;
        building.health = building.maxHealth();
    }
    void addFriendlyTower(SDL_FPoint position) {
        auto& tower=friendlyTowers.emplace_back(position,position,StrategyCampaign::Tower);
        tower.base=0;
        tower.buildingHalfWidth=25;
        tower.health=tower.maxHealth();
    }
    enum class Ending { None, Escape, Awakening, Pardon };
    void defend(SDL_FPoint hall);
    void addWall(SDL_FPoint foot);
    void setWallLevel(int index,int next);
    const Fighter& wall(int index) const { return walls.at(index); }
    const Fighter& friendlyTower(std::size_t index) const { return friendlyTowers.at(index); }
    bool repair(StrategyCampaign::Kind kind, int index, TileModel& terrain, SDL_FPoint hero,
                std::span<const Defender> allies);
    const Fighter& hall() const { return stronghold; }
    void setHallLevel(int next);
    void setTruces(int count);
    bool allied(int base) const { return base>0 && base<=truces; }
    int approaching() const;
    float nextRaid() const { return waveClock; }
    int raiders() const;
    float lethalHallHitIn(float horizon) const;
    void finishHallStrike(float seconds);
    Ending ending() const { return outcome; }
    float downTime() const { return knockedOut; }
    void writeBattle(std::ostream& out,const Player& hero,std::span<const Defender> allies) const;
    bool readBattle(std::istream& in,Player& hero,TileModel& terrain,std::span<Defender> allies,bool legacy=false);
    void revive(std::size_t fighterIndex);
    void setPlayerLevel(int next) { changeLevel(heroLevel,playerHealth,next); }
    void setFighterLevel(std::size_t index, int next);
    void setFriendlyTowerLevel(std::size_t index, int next);
    [[nodiscard]] int friendlyTowerLevel(std::size_t index) const { return friendlyTowers.at(index).level; }
    [[nodiscard]] int playerLevel() const { return heroLevel; }
    [[nodiscard]] int playerHealthLimit() const { return playerMaxHealth + healthBonus(heroLevel); }
    [[nodiscard]] const std::vector<Fighter>& fighters() const { return enemies; }
    [[nodiscard]] bool alive() const {
        return std::any_of(enemies.begin(),enemies.end(),[](const Fighter& e){return e.health>0;});
    }
    [[nodiscard]] SDL_FPoint getPosition() const { return enemies.empty() ? SDL_FPoint{} : enemies.front().position; }
    [[nodiscard]] int health() const { return enemies.empty() ? 0 : enemies.front().health; }
    [[nodiscard]] int remainingPlayerHealth() const { return playerHealth; }
    [[nodiscard]] bool hasTarget() const { return target.has_value(); }
    [[nodiscard]] bool playerInCombat() const {
        return hasTarget() || pendingStrike || attackTime>0 || playerHitCooldown>0;
    }
    [[nodiscard]] bool threatened(SDL_FPoint foot) const {
        return std::any_of(enemies.begin(),enemies.end(),[&](const Fighter& enemy) {
            if (allied(enemy.base) || enemy.health<=0 || (enemy.isBuilding() && enemy.kind!=StrategyCampaign::Tower)) return false;
            const float range=enemy.isBuilding() ? towerRange : detectionRange(enemy.kind);
            return distance(enemy.position,foot)<=range;
        });
    }
    void cancelTarget() { target.reset(); }

    void select(float x, float y, TileModel& terrain, const StrategySprites::Atlas* atlas = nullptr);
    std::optional<std::size_t> targetAt(float x, float y, TileModel& terrain,
                                       const StrategySprites::Atlas* atlas = nullptr, bool preferTower = false) const;
    void setTarget(std::optional<std::size_t> next) {
        target=next && *next<enemies.size() && !allied(enemies[*next].base) ? next : std::nullopt;
    }
    bool canStrike(std::size_t index, SDL_FPoint foot, TileModel& terrain,
                   float reach = strikeRange, bool allowWater = false) const;
    void strike(std::size_t index, int damage, TileModel& terrain);
    SDL_FPoint approach(std::size_t index, SDL_FPoint foot, TileModel& terrain, bool allowWater = false) const;
    static bool clearPath(TileModel& terrain, SDL_FPoint a, SDL_FPoint b, bool allowWater = false);
    static SDL_FPoint movementWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint goal, bool allowWater);

    void assist(Player& player, TileModel* terrain = nullptr) const;

    void requestStrike(bool spin) { pendingStrike = spin ? Attack::Spin : Attack::Slash; }

    void update(double dt, Player& player, TileModel& terrain, std::span<Defender> allies = {});

    void renderEnemy(const Fighter& enemy, SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                     float zoom, float ox, float oy, bool marked = false) const;

    void renderVineAttacks(SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                           float zoom, float ox, float oy) const;
    void renderTowerShots(SDL_Renderer* renderer, TileModel& terrain, float zoom, float ox, float oy) const;
    void renderPlayerEffects(SDL_Renderer* renderer, const Player& player, const StrategySprites::Atlas& atlas,
                             float zoom, float ox, float oy) const;

private:
    static constexpr int healthBonus(int level) { return 2*(level-1); }
    static int changeLevel(int& level, int& health, int next, int maximum=3);
    enum class Attack { Slash, Spin };
    static constexpr float vineRange = 82.0f;
    static constexpr float vineHitRadius = 20.0f;
    static float attackPhase(const Fighter& enemy);
    static constexpr float spinRange = 53.0f;
    static constexpr float detectionRange(StrategyCampaign::Kind kind) {
        return kind == StrategyCampaign::DarkMarshal ? 156.0f : 136.0f;
    }
    SDL_FPoint playerSpawn{};
    std::vector<Fighter> enemies;
    std::vector<Fighter> friendlyTowers;
    std::vector<Fighter> walls;
    Fighter stronghold{};
    int truces=0;
    float waveClock=90, knockedOut=0;
    int wave=0;
    Ending outcome=Ending::None;
    void updateDefence(float elapsed,TileModel& terrain,Player& player,std::span<Defender> allies);
    bool safeToRebuild(const Fighter& site, SDL_FPoint hero, std::span<const Defender> allies) const;
    bool siege(Fighter& enemy,TileModel& terrain,float elapsed);
    SDL_FPoint marchWaypoint(Fighter& enemy,TileModel& terrain,SDL_FPoint goal);
    static constexpr float towerFlight = 0.3f;
    static constexpr float hitRecovery = 0.5f;
    int playerHealth = playerMaxHealth, heroLevel = 1;
    float attackTime = 0, playerHitCooldown = 0;
    Attack attack = Attack::Slash;
    std::optional<Attack> pendingStrike;
    std::optional<std::size_t> strikeVictim;
    float contactAt = -1, impactHeight = 0;
    SDL_FPoint impactFoot{};
    std::optional<std::size_t> target;

    void performStrike(TileModel& terrain, Player& player, SDL_FPoint foot);
    void updateStrike(TileModel& terrain, SDL_FPoint foot, bool grounded);
    static void returnToPost(Fighter& fighter);
    float aimHeight(const Fighter& source, TileModel& terrain) const;
    bool updateTower(Fighter& tower, float elapsed, SDL_FPoint hero, bool heroAvailable,
                     std::span<const Defender> allies);

    static std::optional<std::size_t> chooseVictim(const Fighter& enemy, SDL_FPoint hero,
                                                   bool heroAvailable, std::span<const Defender> allies);
    bool updateEnemy(Fighter& enemy, TileModel& terrain, SDL_FPoint foot, bool grounded, bool canPursue, float elapsed);

    static SDL_FPoint nextDryWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint to,
                                     const Fighter* building = nullptr, bool allowWater = false);

    static float distance(SDL_FPoint a, SDL_FPoint b);
    static SDL_FPoint attackPoint(const Fighter& enemy, SDL_FPoint foot);
    static bool inReach(TileModel& terrain, SDL_FPoint foot, const Fighter& enemy, float reach, bool allowWater = false);
    static bool dry(TileModel& terrain, SDL_FPoint p);
};
