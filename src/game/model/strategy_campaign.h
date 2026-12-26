#pragma once
#include "game/i18n/language.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>
#include "game/core/types.h"
#include "engine/view/sprite_sequence.h"

class StrategyCampaign {
public:
    static constexpr int size = 49;
    static constexpr int heroId = 4;
    static constexpr float attackAnimationTime = 0.38f;
    static constexpr float vineWindup = 0.65f;
    static constexpr float vineRecovery = 0.35f;
    static constexpr float vineDuration = vineWindup + vineRecovery;
    static constexpr float vineCooldown = 1.65f;
    static constexpr float abilityCooldown = 14.0f;
    enum Kind { Hall, Workshop, Mine, Tower, Depot, Worker, Blade, Shield, Spark, Guard, Archer, DarkMarshal, Scout, Bee, Dragonfly, Wall, BuilderHut };
    enum Action { Idle, Move, Attack, Gather, Build, Repair };
    enum Control { Hostile, Contested, Owned };
    struct Entity {
        int id = 0, region = 0;
        Kind kind = Hall;
        bool enemy = false;
        float x = 0, y = 0;
        int hp = 0, progress = 100, upgrade = 0, cargo = 0;
        float cooldown = 0, skill = 0;
        Action action = Idle;
        int target = 0;
        Point destination{};
        SDL_FPoint spriteHeading{1,0};
        float spriteWalk = 0, spriteAttack = 0, spriteWalkRate = 0;
        bool spriteMoving = false;
        int spriteAttackVariant = -1;
        unsigned spriteAttackCount = 0;
        int spriteTargetId = 0;
        SDL_FPoint spriteTarget{};
    };
    struct Region {
        Point center;
        const char* name;
        Control control = Hostile;
        bool explored = false, rewarded = false;
        float defense = 0;
    };
    struct Expedition {
        std::time_t finish = 0;
        int region = 0, fighter = 0, worker = 0;
        bool success = false;
    };

    std::array<Region, 5> regions{{
        {{24,24}, "HEIMAT", Owned, true}, {{24,8},"NORD"},
        {{40,24},"OST"}, {{24,40},"SUED"}, {{8,24},"WEST"}
    }};
    struct Shot { float x, y, targetX, targetY, remaining; };
    struct VineStrike { int caster, target; float x, y, remaining; };
    std::vector<Entity> entities;
    std::vector<Shot> shots;
    std::vector<VineStrike> vines;
    int ore = 100, tier = 1, record = 0, victories = 0;
    Expedition expedition;
    std::string notice = i18n::tr("ARBEITER WAHLEN UND MINE AUF ERZADER BAUEN");
    static constexpr std::array<Point, 5> deposits{{{21,24},{22,7},{41,22},{26,41},{7,26}}};

    static Biome terrain(int x, int y) {
        if (x < 1 || x >= size-1 || y < 1 || y >= size-1) return Biome::ROCK;
        if (std::abs(x-24) <= 2 || std::abs(y-24) <= 2) return Biome::DIRT;
        if (std::abs(x-16) <= 1 && std::abs(y-12)>2 && std::abs(y-36)>2) return Biome::SHALLOW_WATER;
        if (std::abs(x-33)<=1 && std::abs(y-12)>2 && std::abs(y-36)>2) return Biome::ROCK;
        auto forest=static_cast<std::uint32_t>(x/3)*374761393u + static_cast<std::uint32_t>(y/3)*668265263u;
        forest=(forest^(forest>>13))*1274126177u;
        if ((forest^(forest>>16))%6<2) return Biome::FOREST;
        return Biome::GRASS;
    }

    static bool structure(Kind kind) { return kind <= Depot; }
    static bool extraFighter(Kind kind) { return kind >= Scout && kind <= Dragonfly; }
    static bool flying(Kind kind) { return kind == Bee || kind == Dragonfly; }
    static bool fighter(Kind kind) { return (kind >= Blade && kind <= Spark) || extraFighter(kind); }
    static float attackDuration(Kind kind) {
        return kind==Bee ? 0.68f : kind==Dragonfly ? 0.85f : attackAnimationTime;
    }
    static int attackVariants(Kind kind) {
        return kind==DarkMarshal ? 5 : kind==Bee ? 2 : kind==Dragonfly || kind==Scout ? 1 : 3;
    }
    static int maxHealth(Kind kind) {
        constexpr std::array<int, Dragonfly+1> health{220,105,85,125,80,38,74,112,62,45,38,165,74,62,62};
        return health.at(kind);
    }
    static int buildPrice(Kind kind) {
        switch (kind) {
            case Mine: return 25;
            case Tower: return 45;
            case Depot: return 20;
            case Workshop: return 40;
            default: return 0;
        }
    }
    static Point tile(const Entity& e) {
        return {static_cast<int>(std::round(e.x)),static_cast<int>(std::round(e.y))};
    }
    static bool swimming(const Entity& e) {
        const auto p=tile(e);
        const auto biome=terrain(p.x,p.y);
        return !structure(e.kind) && !flying(e.kind) && (biome==Biome::SHALLOW_WATER || biome==Biome::DEEP_WATER);
    }
    static float distance(float ax, float ay, float bx, float by) { return std::hypot(ax-bx,ay-by); }
    int regionAt(Point p) const {
        if (std::max(std::abs(p.x-24),std::abs(p.y-24)) < 8) return 0;
        if (std::abs(p.x-24)>std::abs(p.y-24)) return p.x>24 ? 2 : 4;
        return p.y>24 ? 3 : 1;
    }
    Entity* find(int id) {
        auto it = std::find_if(entities.begin(), entities.end(), [&](const Entity& e){return e.id == id && e.hp > 0;});
        return it == entities.end() ? nullptr : &*it;
    }
    bool reserved(int id) const { return expedition.finish && (id==expedition.fighter || id==expedition.worker); }
    bool isKnown(const Entity& e) const { return !e.enemy || regions[e.region].explored; }

    void reset() {
        entities.reserve(128);
        vines.clear();
        add(Hall,{24,24},false);
        add(Worker,{22,24},false);
        add(Worker,{24,22},false);
        add(Blade,{26,24},false);
        for (int region=1; region<5; ++region) {
            const Point p = regions[region].center;
            add(Workshop,p,true);
            add(Tower,{p.x+1,p.y},true);
            add(region==4 ? DarkMarshal : Guard,{p.x,p.y+1},true);
            add(Archer,{p.x-1,p.y},true);
            add(Worker,{p.x+2,p.y},true);
        }
    }

    void order(const std::vector<int>& ids, Point p, int target) {
        const auto* object = find(target);
        constexpr std::array<Point,13> formation{{{0,0},{0,-1},{1,0},{0,1},{-1,0},
            {1,-1},{1,1},{-1,1},{-1,-1},{0,-2},{2,0},{0,2},{-2,0}}};
        std::size_t slot=0;
        for (int id: ids) {
            auto* e = find(id);
            if (!e || e->enemy || structure(e->kind) || reserved(id)) continue;
            e->destination = p;
            e->target = 0;
            e->action = Move;
            if (!object && ids.size()>1) {
                const auto offset=formation[slot++ % formation.size()];
                const Point nearby{p.x+offset.x,p.y+offset.y};
                if (traversable(nearby)) e->destination=nearby;
            }
            if (!object || object == e) continue;
            if (object->enemy) e->action = Attack;
            else if (e->kind == Worker && object->progress < 100) e->action = Build;
            else if (e->kind == Worker && structure(object->kind) && object->hp<maxHealth(object->kind))
                e->action = Repair;
            else if (e->kind == Worker && object->kind == Mine) e->action = Gather;
            if (e->action != Move) e->target = target;
        }
    }

    bool construct(Kind kind, Point p, const std::vector<int>& ids) {
        if (!walkable(p) || occupied(p) || buildPrice(kind) == 0
            || std::none_of(ids.begin(),ids.end(),[&](int id) {
                const auto* e=find(id); return e && e->kind==Worker && !e->enemy && !reserved(id);
            })) return report(i18n::tr("ARBEITER UND FREIES BAUFELD WAHLEN"));
        const int region = regionAt(p);
        if (kind == Mine && (p.x != deposits[region].x || p.y != deposits[region].y))
            return report(i18n::tr("MINE AUF ERZADER BAUEN"));
        if ((kind==Mine || kind==Depot || kind==Workshop) && regions[region].control != Owned)
            return report(i18n::tr("GEBIET ZUERST SICHERN"));
        if (kind==Workshop && region!=0) return report(i18n::tr("KASERNE IN DER HEIMAT BAUEN"));
        if (kind==Tower && region && distance(p.x,p.y,regions[region].center.x,regions[region].center.y)>6)
            return report(i18n::tr("FRONTTURM IN LAGERNAEHE BAUEN"));
        if (kind==Tower && region && (!regions[region].explored || enemyBase(region)))
            return report(i18n::tr("FEINDLAGER ZUERST AUSSCHALTEN"));
        if (entities.size()>=110) return report(i18n::tr("BAULIMIT ERREICHT"));
        const int cost = buildPrice(kind);
        if (ore < cost) return report(i18n::tr("ZU WENIG ERZ"));
        ore -= cost;
        const int id = add(kind,p,false,0);
        order(ids,p,id);
        return true;
    }

    bool recruit(Kind kind, bool recallHero = false) {
        if (recallHero && (kind != Blade || find(heroId))) return false;
        const Kind source = kind==Worker || recallHero ? Hall : Workshop;
        if (kind!=Worker && !fighter(kind)) return false;
        if ((kind==Shield && tier<2) || (kind==Spark && tier<3))
            return report(i18n::tr("RATHAUS ZUERST AUSBAUEN"));
        auto it=std::find_if(entities.begin(),entities.end(),[&](const Entity& e) {
            return e.hp>0 && !e.enemy && e.kind==source && e.progress==100;
        });
        if (it==entities.end()) return report(i18n::tr("REKRUTIERUNGSGEBAEUDE FEHLT"));
        if (entities.size()>=90) return report(i18n::tr("EINHEITENLIMIT ERREICHT"));
        const int cost = kind==Worker ? 15 : 30;
        if (ore<cost) return report(i18n::tr("ZU WENIG ERZ"));
        const Point center=tile(*it);
        for (int radius=1;radius<=3;++radius) {
            for (int dy=-radius;dy<=radius;++dy) {
                for (int dx=-radius;dx<=radius;++dx) {
                    if (std::max(std::abs(dx),std::abs(dy))!=radius) continue;
                    const Point p{center.x+dx,center.y+dy};
                    if (!walkable(p) || occupied(p)) continue;
                    ore-=cost;
                    add(kind,p,false);
                    if (recallHero) entities.back().id=heroId;
                    return true;
                }
            }
        }
        return report(i18n::tr("AUSGANG BLOCKIERT"));
    }

    bool research() {
        const int cost=60*tier;
        if (tier==3 || ore<cost) return report(i18n::tr("AUSBAU BRAUCHT ERZ UND FREIE STUFE"));
        ore-=cost;
        ++tier;
        notice=i18n::tr("RATHAUS AUSGEBAUT");
        return true;
    }
    bool specialize(int id, int upgrade) {
        auto* e=find(id);
        if (!e || e->enemy || e->kind!=Tower || e->progress<100 || e->upgrade || tier<2 || ore<25)
            return report(i18n::tr("TURMTECHNIK BRAUCHT STUFE 2 UND 25 ERZ"));
        e->upgrade=upgrade;
        ore-=25;
        return true;
    }

    void ability(const std::vector<int>& ids, Point p) {
        for (int id: ids) {
            auto* e=find(id);
            if (!e || e->enemy || !fighter(e->kind) || reserved(id) || e->skill>0 || swimming(*e)) continue;
            if (e->kind==Spark && distance(e->x,e->y,p.x,p.y)>5) continue;
            e->skill=abilityCooldown;
            e->cooldown=0;
            if (e->kind==Shield) {
                for (auto& ally:entities)
                    if (!ally.enemy && ally.hp>0 && !structure(ally.kind) && distance(ally.x,ally.y,e->x,e->y)<=2)
                        ally.hp=std::min(maxHealth(ally.kind),ally.hp+24);
                e->action=Idle;
            } else {
                const float x=e->kind==Spark ? p.x : e->x, y=e->kind==Spark ? p.y : e->y;
                for (auto& foe:entities) if (foe.enemy && foe.hp>0 && distance(x,y,foe.x,foe.y)<=2) {
                    foe.hp-=24;
                    foe.cooldown=std::max(foe.cooldown,2.0f);
                }
            }
        }
    }

    Entity* expeditionFighter(const std::vector<int>& selected) {
        for (int id:selected) {
            auto* unit=find(id);
            if (unit && !unit->enemy && fighter(unit->kind) && !reserved(id)) return unit;
        }
        return nullptr;
    }
    int expeditionChance(int region, const Entity* unit) const {
        return std::clamp(65 + tier*5 + (unit && unit->kind==Shield ? 10 : 0)
                          + (regions[region].explored ? 10 : 0) - threat()*8,20,95);
    }
    bool launch(int region, const std::vector<int>& selected, std::time_t now) {
        if (region<=0 || region>=5 || regions[region].control==Owned || tier<3 || victories<3
            || expedition.finish || ore<60) return report(i18n::tr("EXPEDITION BRAUCHT STUFE 3  3 SIEGE  60 ERZ"));
        auto* unit=expeditionFighter(selected);
        int worker=0;
        for (int id:selected) {
            const auto* candidate=find(id);
            if (candidate && !candidate->enemy && candidate->kind==Worker) { worker=id; break; }
        }
        if (!worker) {
            for (const auto& candidate:entities) {
                if (candidate.enemy || candidate.hp<=0 || candidate.kind!=Worker) continue;
                if (!worker || candidate.action==Idle) worker=candidate.id;
            }
        }
        if (!worker || !unit) return report(i18n::tr("KAEMPFER AUSWAEHLEN  BAUARBEITER BEREITHALTEN"));
        const int warrior=unit->id;
        const int chance=expeditionChance(region,unit);
        auto entropy=static_cast<std::uint64_t>(now) + static_cast<std::uint64_t>(nextId)*0x9e3779b9u;
        entropy^=entropy>>16;
        entropy*=0x85ebca6bu;
        const auto roll=(entropy^(entropy>>13))%100;
        expedition={now+20*60,region,warrior,worker,roll<static_cast<unsigned>(chance)};
        find(warrior)->action=Idle;
        find(worker)->action=Idle;
        ore-=60;
        notice=i18n::tr("EXPEDITION UNTERWEGS");
        return true;
    }

    bool resolve(std::time_t now) {
        if (!expedition.finish || now<expedition.finish) return false;
        auto& r=regions[expedition.region];
        r.explored=true;
        if (expedition.success) {
            for (auto& e:entities) if (e.enemy && e.region==expedition.region) e.hp=0;
            if (!frontTower(expedition.region)) add(Tower,r.center,false);
            hold(expedition.region,false);
            notice=i18n::tr("EXPEDITION HAT GEBIET EROBERT");
        } else notice=i18n::tr("EXPEDITION ZURUECK  FEINDGEBIET ERKUNDET");
        expedition={};
        removeDead();
        return true;
    }

    bool tick(float dt) {
        for (auto& shot:shots) shot.remaining-=dt;
        std::erase_if(shots,[](const Shot& shot){return shot.remaining<=0;});
        for (auto& vine:vines) {
            auto* caster=find(vine.caster);
            if (!caster || reserved(caster->id)) { vine.remaining=0; continue; }
            const float previous=vine.remaining;
            vine.remaining-=dt;
            if (previous>vineRecovery && vine.remaining<=vineRecovery) {
                auto* target=find(vine.target);
                if (target && !reserved(target->id) && !swimming(*target)
                    && distance(target->x,target->y,vine.x,vine.y)<=0.65f)
                    damage(*target,17+(caster->enemy ? threat() : 0));
            }
        }
        std::erase_if(vines,[](const VineStrike& vine){return vine.remaining<=0;});
        for (auto& e:entities) {
            if (e.hp<=0 || reserved(e.id)) continue;
            e.cooldown=std::max(0.0f,e.cooldown-dt);
            e.skill=std::max(0.0f,e.skill-dt);
            if (!e.enemy) {
                for (auto& region:regions)
                    if (distance(e.x,e.y,region.center.x,region.center.y)<=7) region.explored=true;
            }
            if (e.progress<100) continue;
            if (e.kind==Tower) fire(e, e.upgrade==2 ? 19 : 10, 4.2f);
            else if (!structure(e.kind)) {
                e.spriteAttack=std::max(0.0f,e.spriteAttack-dt);
                const SDL_FPoint before{e.x,e.y};
                runOrder(e,dt);
                const float dx=e.x-before.x,dy=e.y-before.y;
                e.spriteMoving=std::hypot(dx,dy)>0.001f;
                const bool timed=swimming(e) || e.kind==DarkMarshal || e.id==heroId;
                const float advance=timed ? dt/(swimming(e) ? 1.0f : 0.72f) :
                    SpriteSequence::unitWalkAdvance({(dx-dy)*TILE_WIDTH*0.5f,(dx+dy)*TILE_HEIGHT*0.5f});
                e.spriteWalkRate=e.spriteMoving && dt>0 ? advance/dt : 0.0f;
                e.spriteWalk=e.spriteMoving ? std::fmod(e.spriteWalk+advance,1.0f) : 0.0f;
                if (e.spriteMoving) e.spriteHeading={dx-dy,(dx+dy)*0.5f};
            }
        }
        if (!find(1)) return false;
        reinforceCamps();
        incomeTimer+=dt;
        raidTimer-=dt;
        if (incomeTimer>=4) {
            incomeTimer-=4;
            ++ore;
        }
        if (raidTimer<=0) {
            raidTimer=std::max(35,85-threat()*6);
            sendRaid();
        } else if (raidTimer<=12 && !warning) {
            warning=true;
            notice=std::string(i18n::tr("FEINDVORSTOSS AUS "))+i18n::tr(regions[nextRaid].name)+i18n::tr(" IN 12 SEK");
        }
        for (int i=1;i<5;++i) updateFront(i,dt);
        removeDead();
        return true;
    }

    void resumeAfterDefeat() {
        raidTimer=25;
        warning=false;
        notice=i18n::tr("RATHAUS GEFALLEN  25 SEK ZUR VORBEREITUNG");
    }

    bool impendingRaid(float dt) const { return raidTimer<=dt; }

    bool save(const std::filesystem::path& path) const {
        if (path.empty()) return false;
        auto temporary=path;
        temporary+=".tmp";
        std::ofstream out(temporary,std::ios::trunc);
        out << "STRATEGY 3\n" << std::setprecision(9)
            << ore << ' ' << tier << ' ' << record << ' ' << victories << ' ' << nextId << ' '
            << raidTimer << ' ' << incomeTimer << ' ' << warning << ' ' << nextRaid << '\n';
        for (const auto& r:regions)
            out << r.control << ' ' << r.explored << ' ' << r.rewarded << ' ' << r.defense << '\n';
        out << expedition.finish << ' ' << expedition.region << ' ' << expedition.fighter << ' '
            << expedition.worker << ' ' << expedition.success << '\n' << entities.size() << '\n';
        for (const auto& e:entities)
            out << e.id << ' ' << e.region << ' ' << e.kind << ' ' << e.enemy << ' ' << e.x << ' ' << e.y
                << ' ' << e.hp << ' ' << e.progress << ' ' << e.upgrade << ' ' << e.cargo << ' '
                << e.cooldown << ' ' << e.skill << ' ' << e.action << ' ' << e.target << ' '
                << e.destination.x << ' ' << e.destination.y << '\n';
        out.close();
        if (!out) return false;
        std::error_code error;
        std::filesystem::rename(temporary,path,error);
        return !error;
    }

    bool load(const std::filesystem::path& path) {
        std::ifstream in(path);
        std::string tag;
        int version=0;
        StrategyCampaign loaded;
        if (!(in>>tag>>version) || tag!="STRATEGY" || (version<1 || version>3)
            || !(in>>loaded.ore>>loaded.tier>>loaded.record>>loaded.victories>>loaded.nextId
                   >>loaded.raidTimer>>loaded.incomeTimer>>loaded.warning>>loaded.nextRaid)
            || loaded.tier<1 || loaded.tier>3 || loaded.nextRaid<1 || loaded.nextRaid>4
            || loaded.ore<0 || loaded.ore>1000000 || loaded.record<0 || loaded.record>4) return false;
        for (auto& r:loaded.regions) {
            int control;
            if (!(in>>control>>r.explored>>r.rewarded>>r.defense) || control<Hostile || control>Owned) return false;
            r.control=static_cast<Control>(control);
        }
        auto& ex=loaded.expedition;
        std::size_t count=0;
        if (!(in>>ex.finish>>ex.region>>ex.fighter>>ex.worker>>ex.success>>count)
            || count>256 || ex.region<0 || ex.region>4 || (ex.finish && !ex.region)) return false;
        for (std::size_t i=0;i<count;++i) {
            Entity e;
            int kind, action;
            if (!(in>>e.id>>e.region>>kind>>e.enemy>>e.x>>e.y>>e.hp>>e.progress>>e.upgrade
                    >>e.cargo>>e.cooldown>>e.skill>>action>>e.target>>e.destination.x>>e.destination.y)
                || kind<Hall || kind>(version==1 ? Archer : version==2 ? DarkMarshal : Dragonfly) || (kind==DarkMarshal && !e.enemy) || action<Idle || action>Repair || e.region<0 || e.region>4
                || e.id<=0 || e.id>=loaded.nextId || loaded.find(e.id) || !std::isfinite(e.x) || !std::isfinite(e.y)
                || e.x<0 || e.y<0 || e.x>=size || e.y>=size || e.progress<0 || e.progress>100) return false;
            e.kind=static_cast<Kind>(kind);
            e.action=static_cast<Action>(action);
            if (e.hp>maxHealth(e.kind) || e.destination.x<0 || e.destination.x>=size || e.destination.y<0 || e.destination.y>=size) return false;
            loaded.entities.push_back(e);
        }
        const auto* hall=loaded.find(1);
        if (!hall || hall->kind!=Hall || hall->enemy) return false;
        if (version==1 && loaded.regions[4].control==Hostile) {
            auto guard=std::find_if(loaded.entities.begin(),loaded.entities.end(),[](const Entity& e) {
                return e.enemy && e.region==4 && e.kind==Guard && e.hp>0;
            });
            if (guard!=loaded.entities.end()) {
                guard->hp=guard->hp*maxHealth(DarkMarshal)/maxHealth(Guard);
                guard->kind=DarkMarshal;
            }
        }
        *this=std::move(loaded);
        return true;
    }

private:
    static constexpr std::array<Point,4> directions{{{1,0},{0,1},{-1,0},{0,-1}}};
    int nextId=1, nextRaid=1;
    float raidTimer=95, incomeTimer=0;
    bool warning=false;

    bool report(const char* message) { notice=message; return false; }
    int threat() const { return 1 + (tier-1) + record/2; }
    int add(Kind kind, Point p, bool enemy, int progress=100) {
        entities.push_back({nextId++,regionAt(p),kind,enemy,static_cast<float>(p.x),static_cast<float>(p.y),
                            maxHealth(kind),progress});
        return entities.back().id;
    }
    void removeDead() {
        std::erase_if(entities,[&](const Entity& e){
            if (e.hp>0) return false;
            routes.erase(e.id);
            return true;
        });
    }
    static bool traversable(Point p) { return terrain(p.x,p.y)!=Biome::ROCK; }
    static bool walkable(Point p) {
        const auto biome=terrain(p.x,p.y);
        return biome!=Biome::ROCK && biome!=Biome::SHALLOW_WATER;
    }
    bool occupied(Point p) const {
        return std::any_of(entities.begin(),entities.end(),[&](const Entity& e) {
            return e.hp>0 && tile(e).x==p.x && tile(e).y==p.y;
        });
    }
    bool enemyBase(int region) const {
        return std::any_of(entities.begin(),entities.end(),[&](const Entity& e) {
            return e.hp>0 && e.enemy && e.region==region && (e.kind==Workshop || e.kind==Tower);
        });
    }
    Entity* frontTower(int region) {
        auto it=std::find_if(entities.begin(),entities.end(),[&](const Entity& e) {
            return e.hp>0 && !e.enemy && e.kind==Tower && e.region==region && e.progress==100;
        });
        return it==entities.end() ? nullptr : &*it;
    }

    void walk(Entity& e, Point goal, float dt) {
        if (!traversable(goal)) return;
        const Point start=tile(e);
        const float speed=(e.kind==Shield ? 2.2f : e.kind==Blade ? 3.4f : 2.8f)
            * (e.enemy && e.skill>0 ? 0.55f : 1.0f) * (swimming(e) ? 0.55f : 1.0f);
        if (start.x==goal.x && start.y==goal.y) {
            const float dx=goal.x-e.x,dy=goal.y-e.y,gap=std::hypot(dx,dy);
            if (gap<=speed*dt) { e.x=goal.x; e.y=goal.y; }
            else { e.x+=dx/gap*speed*dt; e.y+=dy/gap*speed*dt; }
            return;
        }
        // Keep the next tile until the unit reaches its center.
        const int startKey=start.y*size+start.x, goalKey=goal.y*size+goal.x;
        auto& path=routes[e.id];
        if (path.goal!=goalKey || path.index>=path.points.size()) {
            path={goalKey,0,{}};
            std::array<int,size*size> previous;
            previous.fill(-1);
            previous[startKey]=startKey;
            std::array<int,size*size> queue;
            queue[0]=startKey;
            for (int head=0,tail=1;head<tail && previous[goalKey]<0;++head) {
                const int cell=queue[head];
                for (const auto d:directions) {
                    const Point p{cell%size+d.x,cell/size+d.y};
                    if (!traversable(p)) continue;
                    const int next=p.y*size+p.x;
                    if (previous[next]>=0) continue;
                    previous[next]=cell;
                    queue[tail++]=next;
                }
            }
            if (previous[goalKey]<0) return;
            for (int key=goalKey;key!=startKey;key=previous[key]) path.points.push_back({key%size,key/size});
            std::reverse(path.points.begin(),path.points.end());
        }
        const auto point=path.points[path.index];
        const float dx=point.x-e.x,dy=point.y-e.y, gap=std::hypot(dx,dy);
        if (gap<=speed*dt) {
            e.x=point.x;
            e.y=point.y;
            ++path.index;
        } else {
            e.x+=dx/gap*speed*dt;
            e.y+=dy/gap*speed*dt;
        }
    }
    struct Route { int goal=-1; std::size_t index=0; std::vector<Point> points; };
    std::unordered_map<int,Route> routes;

    Entity* nearestEnemy(const Entity& e,float range) {
        Entity* target=nullptr;
        for (auto& other:entities) {
            if (other.hp<=0 || other.enemy==e.enemy || reserved(other.id)) continue;
            const float gap=distance(e.x,e.y,other.x,other.y);
            if (gap<=range) { target=&other; range=gap; }
        }
        return target;
    }
    void damage(Entity& target,int amount) {
        for (const auto& ally:entities) {
            if (ally.kind==Shield && !ally.enemy && !target.enemy && ally.hp>0
                && ally.skill>10 && !reserved(ally.id) && distance(ally.x,ally.y,target.x,target.y)<2.2f) {
                amount=std::max(1,amount/2);
                break;
            }
        }
        target.hp-=amount;
    }
    void fire(Entity& e,int damageAmount,float range) {
        if (e.cooldown>0) return;
        if (auto* target=nearestEnemy(e,range)) {
            damage(*target,damageAmount+(e.enemy ? threat()-1 : 0));
            shots.push_back({e.x,e.y,target->x,target->y,0.27f});
            if (e.upgrade==1) target->skill=1.65f;
            e.cooldown=1.15f;
        }
    }
    void reinforceCamps() {
        std::array<bool,5> reinforce{};
        for (auto& e:entities) {
            if (e.hp<=0 || !e.enemy) continue;
            if (e.kind==Workshop && e.cooldown<=0) {
                e.cooldown=28;
                const int count=static_cast<int>(std::count_if(entities.begin(),entities.end(),[&](const Entity& unit) {
                    return unit.hp>0 && unit.enemy && unit.region==e.region && unit.action!=Attack
                        && (unit.kind==Guard || unit.kind==Archer);
                }));
                reinforce[e.region]=count<std::min(4,1+threat());
            }
            if (e.kind==Worker && e.action==Idle) {
                for (const auto& building:entities) {
                    if (building.enemy && building.region==e.region && building.hp>0
                        && structure(building.kind) && building.hp<maxHealth(building.kind)) {
                        e.action=Repair;
                        e.target=building.id;
                        break;
                    }
                }
            }
        }
        for (int i=1;i<5;++i) {
            const auto p=regions[i].center;
            if (reinforce[i] && entities.size()<110) add(threat()>=3? Archer:Guard,{p.x-1,p.y+1},true);
        }
    }
    static void animateAttack(Entity& e,const Entity& target) {
        const float dx=target.x-e.x,dy=target.y-e.y;
        e.spriteHeading={dx-dy,(dx+dy)*0.5f};
        e.spriteAttackVariant=(e.spriteAttackVariant+1)%attackVariants(e.kind);
        ++e.spriteAttackCount;
        e.spriteTargetId=target.id;
        e.spriteTarget={target.x,target.y};
        e.spriteAttack=attackDuration(e.kind);
    }
    void runOrder(Entity& e,float dt) {
        if (e.kind==DarkMarshal && e.spriteAttack>0) return;
        auto* target=find(e.target);
        if (target && reserved(target->id)) target=nullptr;
        if (e.action==Move) {
            walk(e,e.destination,dt);
            if (distance(e.x,e.y,e.destination.x,e.destination.y)<0.05f) e.action=Idle;
            return;
        }
        if (e.action==Attack || (e.action==Idle && e.kind!=Worker)) {
            const float range=e.kind==DarkMarshal || flying(e.kind) ? 2.8f : e.kind==Archer || e.kind==Spark ? 4.0f : 1.35f;
            if (e.kind==DarkMarshal && e.enemy) {
                auto* hero=find(heroId);
                if (hero && !reserved(heroId) && distance(e.x,e.y,hero->x,hero->y)<=5.0f) target=hero;
            }
            if (!target) target=nearestEnemy(e,e.enemy ? 5.0f : range);
            if (!target) { e.action=Idle; return; }
            if (swimming(e) || distance(e.x,e.y,target->x,target->y)>range) walk(e,tile(*target),dt);
            else if (e.cooldown<=0) {
                animateAttack(e,*target);
                if (e.kind==DarkMarshal) {
                    vines.push_back({e.id,target->id,target->x,target->y,vineDuration});
                    e.spriteAttack=vineDuration;
                    e.cooldown=vineCooldown;
                } else {
                    damage(*target,(e.kind==Worker ? 3 : 9)+(e.enemy ? threat() : 0));
                    if (e.kind==Archer || e.kind==Spark) shots.push_back({e.x,e.y,target->x,target->y,0.27f});
                    e.cooldown=e.kind==Blade ? 0.58f : 0.95f;
                }
            }
            return;
        }
        if (!target || e.action==Idle) { e.action=Idle; return; }
        if (e.action==Gather && e.cargo>0) {
            Entity* depot=find(1);
            float gap=std::numeric_limits<float>::infinity();
            for (auto& other:entities) {
                if (other.hp<=0 || other.enemy || other.progress<100
                    || (other.kind!=Hall && other.kind!=Depot) || regions[other.region].control!=Owned) continue;
                const float d=distance(e.x,e.y,other.x,other.y);
                if (d<gap) { gap=d; depot=&other; }
            }
            if (!depot) return;
            if (swimming(e) || gap>1.4f) walk(e,tile(*depot),dt);
            else { ore+=e.cargo; e.cargo=0; }
            return;
        }
        if (swimming(e) || distance(e.x,e.y,target->x,target->y)>1.4f) { walk(e,tile(*target),dt); return; }
        if (e.cooldown>0) return;
        e.cooldown=0.5f;
        animateAttack(e,*target);
        if (e.action==Build) {
            target->progress=std::min(100,target->progress+8);
            if (target->progress==100) e.action=target->kind==Mine ? Gather : Idle;
        } else if (e.action==Gather && target->progress==100 && regions[target->region].control==Owned) {
            e.cargo=target->region ? 9 : 5;
            e.cooldown=2.0f;
        } else if (e.action==Repair) {
            if (target->hp>=maxHealth(target->kind)) {
                e.action=target->kind==Mine ? Gather : Idle;
                return;
            }
            if (e.enemy || ore>0) {
                target->hp=std::min(maxHealth(target->kind),target->hp+7);
                if (!e.enemy) --ore;
            }
        }
    }
    void raid(int region,int target,int number) {
        constexpr std::array<Point,5> approaches{{{24,24},{24,2},{46,24},{24,46},{2,24}}};
        const auto p=approaches[region];
        for (int i=0;i<number && entities.size()<110;++i) {
            const int lateral=(i%3)-1;
            const Point spawn{p.x+(region%2 ? lateral : 0),p.y+(region%2 ? 0 : lateral)};
            if (!walkable(spawn)) continue;
            add(i%3==2 ? Archer : Guard,spawn,true);
            entities.back().action=Attack;
            entities.back().target=target;
        }
    }
    void sendRaid() {
        warning=false;
        int region=nextRaid;
        nextRaid=1+nextRaid%4;
        if (auto* tower=frontTower(region)) raid(region,tower->id,2+threat()/2);
        else raid(region,1,1+threat()/2);
        if (threat()>=4 && region%2==0) {
            const int flank=1+region%4;
            if (auto* tower=frontTower(flank)) raid(flank,tower->id,2);
            else raid(flank,1,2);
            notice=i18n::tr("FEINDVORSTOSS AN ZWEI FRONTEN");
        } else notice=std::string(i18n::tr("FEINDVORSTOSS AUS "))+i18n::tr(regions[region].name);
    }
    void hold(int region,bool personal) {
        auto& r=regions[region];
        r.control=Owned;
        r.defense=0;
        if (!r.rewarded) {
            ore+=45;
            r.rewarded=true;
            if (personal) ++victories;
        }
        int holdings=0;
        for (std::size_t i=1;i<regions.size();++i) holdings+=regions[i].control==Owned;
        record=std::max(record,holdings);
    }
    void updateFront(int i,float dt) {
        auto& r=regions[i];
        const auto* tower=frontTower(i);
        if (!tower) {
            if (r.control==Owned || r.defense>0) r.control=Contested;
            r.defense=0;
            return;
        }
        if (r.control==Owned || enemyBase(i)) return;
        if (r.defense<=0) {
            r.control=Contested;
            r.defense=60;
            notice=i18n::tr("FRONTTURM HALTEN  GEGENANGRIFF KOMMT");
        }
        if (r.defense>30 && r.defense-dt<=30) raid(i,tower->id,2+threat()/2);
        r.defense-=dt;
        if (r.defense<=0) {
            hold(i,true);
            notice=i18n::tr("GEBIET GESICHERT  ERZ ERHALTEN");
        }
    }
};
