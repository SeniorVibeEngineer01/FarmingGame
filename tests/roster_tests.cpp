#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>
#include "engine/view/character_animation.h"
#include "game/controller/tile_scene.h"
#include "game/model/village_supplies.h"
#include "game/view/strategy_atlas.h"
#include "game/view/upgrade_menu.h"

uint32_t g_tilesRendered=0;
uint32_t g_glyphRectsDrawn=0;
void checkVillageEconomy();
void checkRailTraffic(SDL_Renderer* renderer);
void levelEconomyTests();
void checkVillageUpgrades();
void levelCombatTests(SDL_Renderer* renderer);
void checkBaseLayout();
void checkVillageCombat(SDL_Renderer* renderer);
void checkAllyAttacks();
void checkAttackArt(SDL_Renderer* renderer);
void checkFriendlyInteractions(SDL_Renderer* renderer, SDL_Surface* surface);

using Campaign = StrategyCampaign;
using StrategySprites::UnitClip;
using StrategySprites::UnitMotion;
using Image = std::vector<Uint8>;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"%s: %s\n",message,SDL_GetError());
        std::exit(1);
    }
}

static constexpr SDL_Color white{255,255,255,255};
static constexpr SDL_FPoint anchor{96,96};

static Image captureSprite(SDL_Renderer* renderer, const auto& paint) {
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    paint();
    const SDL_Rect region{48,12,96,96};
    SDL_Surface* image=SDL_RenderReadPixels(renderer,&region);
    require(image!=nullptr,"Read character image");
    Image pixels;
    int visible=0;
    for (int y=0;y<image->h;++y) for (int x=0;x<image->w;++x) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a),"Read character pixel");
        visible+=r!=0 || g!=0 || b!=0;
        pixels.insert(pixels.end(),{r,g,b});
    }
    SDL_DestroySurface(image);
    require(visible>100,"Each motion must draw a figure at its anchor");
    return pixels;
}

static Image draw(SDL_Renderer* renderer, const StrategySprites::Atlas& atlas,
                  const Campaign::Entity& unit, UnitMotion motion) {
    return captureSprite(renderer,[&]{atlas.draw(renderer,unit,anchor,2,white,motion);});
}

static void checkLevelArtwork(SDL_Renderer* renderer) {
    StrategySprites::Atlas atlas(renderer);
    const auto compare=[](const char* name, const auto& poses) {
        std::array<std::vector<Image>,3> ranks;
        for (int level=1;level<=3;++level) poses(level,ranks[level-1]);
        for (std::size_t pose=0;pose<ranks[0].size();++pose) {
            for (int i=0;i<2;++i) for (int j=i+1;j<3;++j) {
                if (ranks[i][pose]==ranks[j][pose]) {
                    std::fprintf(stderr,"%s pose %zu repeats levels %d and %d\n",name,pose,i+1,j+1);
                    require(false,"Every animation path selects the equipped sprite");
                }
            }
        }
    };
    const auto team=[&](const auto& roster,bool enemy) {
        for (const auto& role : roster) compare(role.name,[&](int level,std::vector<Image>& poses) {
            Campaign::Entity unit;
            unit.kind=role.kind;
            unit.enemy=enemy;
            UnitMotion motion;
            motion.level=level;
            motion.look=role.look;
            motion.phase=0.15f;
            for (auto facing : {SDL_FPoint{1,0},SDL_FPoint{-1,-1}}) {
                motion.heading=facing;
                for (auto clip : {UnitClip::Idle,UnitClip::Walk,UnitClip::Swim}) {
                    if (Campaign::flying(role.kind) && clip==UnitClip::Swim) continue;
                    motion.clip=clip;
                    motion.idleSeconds=0;
                    poses.push_back(draw(renderer,atlas,unit,motion));
                    if (clip==UnitClip::Idle) {
                        motion.idleSeconds=3.45;
                        poses.push_back(draw(renderer,atlas,unit,motion));
                    }
                }
                const int variants=role.look==TroopLook::Brummfels?1:role.kind==Campaign::DarkMarshal?5:3;
                motion.clip=UnitClip::Attack;
                for (int i=0;i<variants;++i) {
                    motion.attackVariant=i;
                    poses.push_back(draw(renderer,atlas,unit,motion));
                }
            }
        });
    };
    team(VillageRoster::home,false);
    team(VillageRoster::marshal,true);
    team(VillageRoster::golem,true);
    compare("Flower hero",[&](int level,std::vector<Image>& poses) {
        CharacterAnimation hero(renderer);
        const auto snapshot=[&] {
            poses.push_back(captureSprite(renderer,[&]{hero.render(renderer,64,38,2,0,0,level);}));
        };
        snapshot();
        hero.update(3.35,0,0,0);
        snapshot();
        hero.update(0.1,1,0,5);
        snapshot();
        for (int i=0;i<5;++i) {
            hero.playAttack(false,{1,0});
            hero.update(hero.attackDuration()/2,0,0,0);
            snapshot();
        }
        hero.setSwimming(true);
        hero.update(0.25,1,0,6);
        snapshot();
    });
    compare("Village architecture",[&](int level,std::vector<Image>& poses) {
        UnitMotion art;
        art.level=level;
        for (auto kind : {Campaign::Hall,Campaign::Workshop,Campaign::Mine,Campaign::Tower,Campaign::Depot}) {
            Campaign::Entity building;
            building.kind=kind;
            for (bool enemy : {false,true}) {
                building.enemy=enemy;
                poses.push_back(draw(renderer,atlas,building,art));
            }
        }
    });
    // Sample the middle of each 160 ms cel and then the beginning of the next cycle.
    atlas.update(0.08f);
    for (int level=1;level<=BuildingLevels::maximum;++level) {
        for (int index=0;index<3;++index) {
            const auto render=[&] { return captureSprite(renderer,[&]{atlas.drawPost(renderer,index,level,anchor,2);}); };
            const auto first=render();
            std::set<Image> frames;
            for (int i=0;i<8;++i) {
                frames.insert(render());
                atlas.update(0.16f);
            }
            require(frames.size()==8 && render()==first,"Trade buildings loop through eight frames at every level");
        }
        UnitMotion art;
        art.level=level;
        Campaign::Entity building;
        for (auto kind : {Campaign::Hall,Campaign::Workshop,Campaign::Mine,Campaign::Tower,Campaign::Depot}) {
            building.kind=kind;
            for (bool enemy : {false,true}) {
                building.enemy=enemy;
                // Repeat a full flutter cycle in a steady breeze, away from a wind change.
                DayCycle day;
                day.advance(.08);
                atlas.syncWind(day);
                const auto first=draw(renderer,atlas,building,art);
                std::set<Image> frames;
                for (int i=0;i<8;++i) {
                    frames.insert(draw(renderer,atlas,building,art));
                    atlas.update(0.16f);
                    day.advance(.16);
                    atlas.syncWind(day);
                }
                require(frames.size()==8,"Every building animates at all levels");
                require(draw(renderer,atlas,building,art)==first,"Buildings loop after 1.28 seconds");
            }
        }
    }
}

static void checkArtwork(SDL_Renderer* renderer) {
    StrategySprites::Atlas atlas(renderer);
    std::set<Image> distinct;
    const auto check=[&](const auto& roster, bool enemy) {
        for (const auto& role : roster) {
            Campaign::Entity unit;
            unit.kind=role.kind;
            unit.enemy=enemy;
            UnitMotion motion;
            motion.look=role.look;
            distinct.insert(draw(renderer,atlas,unit,motion));
            const bool golem=role.look==TroopLook::Brummfels;
            if (Campaign::flying(role.kind)) {
                for (float sign : {-1.0f,1.0f}) {
                    UnitMotion flight{{sign,0}};
                    flight.idleSeconds=0;
                    const auto hover=draw(renderer,atlas,unit,flight);
                    flight.clip=UnitClip::Walk;
                    require(draw(renderer,atlas,unit,flight)==hover,"Flight starts on the same sprite as hovering");
                    flight.clip=UnitClip::Attack;
                    flight.attackTarget=SDL_FPoint{anchor.x+67*sign,anchor.y-34};
                    for (int i=0;i<3;++i) {
                        flight.attackVariant=i;
                        for (float edge : {0.0f,1.0f}) {
                            flight.phase=edge;
                            require(draw(renderer,atlas,unit,flight)==hover,"A flying attack starts and ends on the same body");
                        }
                    }
                }
            }
            std::set<Image> attacks;
            for (int strike=0;strike<3;++strike) {
                motion.clip=UnitClip::Attack;
                motion.phase=0.42f;
                motion.attackSeed=strike+1;
                motion.attackVariant=strike%Campaign::attackVariants(role.kind);
                attacks.insert(draw(renderer,atlas,unit,motion));
            }
            if (golem) {
                motion.clip=UnitClip::Spin;
                require(attacks.contains(draw(renderer,atlas,unit,motion)),"Only the stomp is displayed");
            }
            require(attacks.size()==(golem?1:3),"Every troop uses its own authored attacks");
            for (float sign : {-1.0f,1.0f}) {
                motion.heading={sign,0};
                motion.clip=UnitClip::Walk;
                const auto walk=draw(renderer,atlas,unit,motion);
                if (!Campaign::flying(role.kind)) {
                    motion.clip=UnitClip::Swim;
                    require(draw(renderer,atlas,unit,motion)!=walk,"The water pose differs from walking on land");
                    motion.clip=UnitClip::SwimIdle;
                    draw(renderer,atlas,unit,motion);
                }
            }
        }
    };
    static_assert(VillageRoster::home.size()==6 && VillageRoster::marshal.size()==4 && VillageRoster::golem.size()==1);
    static_assert(VillageRoster::golem.front().look==TroopLook::Brummfels);
    check(VillageRoster::home,false);
    check(VillageRoster::marshal,true);
    check(VillageRoster::golem,true);
    require(distinct.size()==11,"All six companions and five opponents have distinct artwork");
}

static void checkFlowerAttacks(SDL_Renderer* renderer, SDL_Surface* surface, const char* path) {
    SDL_SetRenderDrawColor(renderer,28,37,48,255);
    SDL_RenderClear(renderer);
    constexpr const char* names[]{"ROSENWIRBEL","BLUETENFAECHER","RANKENPEITSCHE","SONNENBOGEN","LOTUSBEBEN"};
    for (int row=0;row<4;++row) {
        CharacterAnimation flower(renderer);
        const float side=row==3 ? -1.0f : 1.0f;
        for (int variant=0;variant<5;++variant) {
            const float contact=flower.playAttack(false,{side,0});
            flower.update(contact*(row==0 ? 0.6f : row==2 ? 1.23f : 1.0f)+0.001f,0,0,0);
            const float x=110.0f+220*variant-35*side, y=156.0f+202*row;
            SDL_SetRenderDrawColor(renderer,246,209,148,255);
            if (!row) SDL_RenderDebugText(renderer,x-22,20,names[variant]);
            const SDL_FPoint target{x+68*side,y};
            flower.renderImpact(renderer,{x,y},target,19,2);
            if (variant>=3 && (row==1 || row==3)) {
                bool lit=false;
                SDL_FlushRenderer(renderer);
                for (int dy=-48;dy<=0 && !lit;++dy) for (int dx=-5;dx<=5;++dx) {
                    Uint8 r,g,b,a;
                    if (SDL_ReadSurfacePixel(surface,static_cast<int>(target.x)+dx,static_cast<int>(y)+dy,&r,&g,&b,&a)
                        && (r>180 || g>180)) lit=true;
                }
                require(lit,"Both special attacks strike at the projected enemy, in either direction");
            }
            flower.render(renderer,x-64,y-116,4);
        }
    }
    SDL_RenderPresent(renderer);
    if (path) {
        const std::string file=std::string(path).substr(0,std::string(path).find_last_of('.'))+"-flower.png";
        require(IMG_SavePNG(surface,file.c_str()),"Save the flower hero's five attacks");
    }

    TileModel terrain(Selection{}, +[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(64,64);
    Player player(renderer,&terrain);
    require(player.setFootPosition(home),"Place the flower hero");
    SkeletonEncounter battle;
    const SDL_FPoint hall{home.x+60,home.y};
    battle.addBuilding(hall,Campaign::Hall,35,1);
    terrain.addStructureFootprint(hall,35);
    battle.setTarget(0);
    battle.update(0,player,terrain);
    CharacterAnimation reference(renderer);
    constexpr float tick=1.0f/256;
    for (int variant=0;variant<5;++variant) {
        const auto delay=reference.playAttack(false,{1,0});
        const auto duration=reference.attackDuration();
        require(duration>=(variant<3 ? 1.3f : 2.3f) && delay>0.5f && duration-delay>0.4f,
                "The full flower attack leaves time for preparation and recovery");
        const int cycle=static_cast<int>(std::ceil(duration/tick));
        int frame=0;
        while (battle.health()==10-variant && frame<cycle) {
            ++frame;
            player.update(tick);
            battle.update(tick,player,terrain);
        }
        require(battle.health()==9-variant && std::abs(frame*tick-delay)<=tick+0.0001f,
                "Each flower attack lands once on its contact frame");
        for (;frame<cycle;++frame) {
            player.update(tick);
            battle.update(tick,player,terrain);
        }
        require(battle.health()==9-variant,"Recovery cannot hit twice");
    }
    require(player.setFootPosition({home.x-100,home.y}),"Move out of melee range during windup");
    for (int i=0;i<256;++i) battle.update(tick,player,terrain);
    require(battle.health()==5,"An out-of-range slash misses");
}

static void checkReplacements() {
    TileModel terrain(Selection{}, +[](int,int){return Biome::GRASS;});
    IsoBases bases;
    require(bases.place(terrain,TileModel::tileToWorld(64,64)),"Build the villages");
    SkeletonEncounter battle;
    for (const auto& building : bases.buildings)
        if (building.enemy) battle.addBuilding(building.foot,building.kind,building.buildingHalfWidth(),building.base);
    const auto guard=battle.fighters().size();
    battle.addFighter(bases.enemyPosts[0][1],Campaign::Guard);
    battle.addFighter(bases.enemyPosts[0][0],Campaign::DarkMarshal);
    battle.addFighter(bases.enemyPosts[1][0],Campaign::Guard,TroopLook::Brummfels,2);
    VillageSupplies supplies;
    std::vector<SkeletonEncounter::Defender> allies{{bases.allies[0].foot,3,3}};
    supplies.update(12,bases,battle);
    require(!supplies.replace(0,bases,allies),"Cannot buy an occupied post");
    allies[0].health=0;
    require(supplies.replace(0,bases,allies) && allies[0].health==3 && supplies.economy().ore(0)==15,
            "The player can replace a fallen worker at the original post");
    require(!supplies.replace(0,bases,allies) && supplies.economy().ore(0)==15,"No double charge");
    for (std::size_t i=guard;i<guard+3;++i) battle.strike(i,100,terrain);
    supplies.update(8,bases,battle);
    require(battle.fighters()[guard].health>0 && supplies.economy().ore(1)==18,
            "Guards are replaced from their own treasury");
    require(!battle.fighters()[guard+1].health && !battle.fighters()[guard+2].health,
            "Neither hero can be purchased back");
    for (std::size_t i=0;i<guard;++i) {
        const auto& building=battle.fighters()[i];
        if (building.base==1 && building.kind==Campaign::Workshop) battle.strike(i,100,terrain);
    }
    battle.strike(guard,100,terrain);
    supplies.update(30,bases,battle);
    require(!battle.fighters()[guard].health && supplies.economy().ore(1)==90,
            "A destroyed workshop stops reinforcements while the depot keeps receiving ore");
    require(supplies.economy().ore(2)==120,"The other village keeps its own supply line");
    for (std::size_t i=0;i<guard;++i) {
        const auto& building=battle.fighters()[i];
        if (building.base==1 && building.kind==Campaign::Depot) battle.strike(i,100,terrain);
    }
    supplies.update(30,bases,battle);
    require(supplies.economy().ore(1)==90,"Destroying the depot stops deliveries without erasing stored ore");
}

static void preview(SDL_Renderer* renderer, const char* path) {
    SDL_SetRenderDrawColor(renderer,28,37,48,255);
    SDL_RenderClear(renderer);
    StrategySprites::Atlas atlas(renderer);
    CharacterAnimation hero(renderer);
    const auto row=[&](const auto& roster, const char* name, int base) {
        const float y=base*156.0f;
        SDL_SetRenderDrawColor(renderer,255,194,106,255);
        SDL_RenderDebugText(renderer,22,y+10,name);
        if (!base) {
            hero.render(renderer,46,y+58,2);
            SDL_SetRenderDrawColor(renderer,245,226,194,255);
            SDL_RenderDebugText(renderer,38,y+130,"BLUMENHELD");
        }
        for (std::size_t i=0;i<roster.size();++i) {
            const auto index=i+(base==0);
            const float x=78.0f+index*156,y0=y+116;
            Campaign::Entity unit;
            unit.kind=roster[i].kind;
            unit.enemy=base!=0;
            UnitMotion motion;
            motion.look=roster[i].look;
            atlas.draw(renderer,unit,{x,y0},3,white,motion);
            SDL_SetRenderDrawColor(renderer,245,226,194,255);
            SDL_RenderDebugText(renderer,x-4*SDL_strlen(roster[i].name),y0+14,roster[i].name);
        }
    };
    row(VillageRoster::home,"BLUMENHELD",0);
    row(VillageRoster::marshal,"DUNKLER MARSCHALL",1);
    row(VillageRoster::golem,"BRUMMFELS",2);
    const SDL_Rect region{0,0,7*156,3*156};
    auto* image=SDL_RenderReadPixels(renderer,&region);
    require(image && IMG_SavePNG(image,path),"Save character preview");
    SDL_DestroySurface(image);
}

static void checkDayCycle(SDL_Renderer* renderer, SDL_Surface* surface) {
    DayCycle cycle;
    const auto noon=cycle.light();
    require(cycle.hour()==12 && noon.night==0 && noon.strength==1,"New villages start in daylight");
    cycle.advance(-1);
    cycle.advance(std::numeric_limits<double>::infinity());
    cycle.advance(DayCycle::period*2.5);
    require(cycle.hour()==0 && cycle.light().strength<.4f && cycle.light().night==1,
            "The cycle wraps to a much weaker moon even after large steps");
    VillageLight light(renderer);
    light.sky=cycle.light();
    SDL_SetRenderDrawColor(renderer,180,180,180,255);
    SDL_RenderClear(renderer);
    light.lamp({100,100},1,Campaign::Mine);
    light.finish();
    SDL_FlushRenderer(renderer);
    const auto sample=[&](int x,int y) {
        SDL_Color color;
        require(SDL_ReadSurfacePixel(surface,x,y,&color.r,&color.g,&color.b,&color.a),"Read night light");
        return color;
    };
    const auto ground=sample(20,20),window=sample(84,84);
    require(ground.r<ground.g && ground.g<ground.b && ground.b<180 && ground.r>50,
            "Night stays blue and readable");
    require(window.r>ground.r+100 && window.r-ground.r>window.b-ground.b+40,
            "The mine lantern adds warm light to the blue ground");

    VillageBuilder builder(5,{},false);
    const auto shine=[&](VillageBuilder::Motion motion,SDL_FPoint target,float night) {
        SDL_SetRenderDrawColor(renderer,30,30,30,255);
        SDL_RenderClear(renderer);
        light.sky.night=night;
        builder.motion=motion;
        light.headlamp(builder,{100,100},target,1);
        SDL_FlushRenderer(renderer);
    };
    shine(VillageBuilder::Walking,{152,100},1);
    const auto pool=sample(152,100);
    require(pool.r>80 && pool.r>pool.b && sample(103,71).r>160 && sample(48,100).r==30,
            "The walking lamp lights the helmet and the path ahead");
    builder.left=true;
    shine(VillageBuilder::Walking,{48,100},.6f);
    require(sample(48,100).r>30 && sample(48,100).r<pool.r && sample(152,100).r==30,
            "The light follows a turn and fades at twilight");
    builder.phase=5.f/8;
    for (auto work:{VillageBuilder::Hammering,VillageBuilder::Chopping}) {
        shine(work,{82,work==VillageBuilder::Chopping ? 100.f : 84.f},1);
        require(sample(93,73).r>160 && sample(82,91).r>55,"Lamp tracks the head and tool contact");
    }
    shine(VillageBuilder::Idle,{82,100},1);
    require(sample(93,73).r==30 && sample(82,91).r==30,"Resting builders switch off their lamps");
    shine(VillageBuilder::Chopping,{82,100},noon.night);
    require(sample(93,73).r==30 && sample(82,91).r==30,"Daylight needs no work lamp");

    cycle.advance(DayCycle::period*7/24);
    const auto morning=cycle.light();
    cycle.advance(DayCycle::period*10/24);
    const auto evening=cycle.light();
    require(morning.cast.x>1 && evening.cast.x<-1 && morning.cast.y>noon.cast.y &&
            morning.warmth>.5f && evening.warmth>.5f,"Low sun lengthens and reverses the cast");
    cycle.advance(.125);
    std::stringstream save;
    cycle.write(save);
    DayCycle restored;
    require(restored.read(save) && restored.hour()==cycle.hour(),"Save fractional time exactly");
    for (auto invalid:{"DAY1 -1","DAY1 720","DAY1 x","DAY2 90"}) {
        std::istringstream input(invalid);
        require(!restored.read(input) && restored.hour()==cycle.hour(),"Reject invalid clock records");
    }
    std::istringstream old(" WOODLAND1 0");
    DayCycle legacy;
    require(legacy.read(old) && legacy.hour()==12 && old.peek()=='W',"Leave legacy forest data intact");
}

static void checkFigureShadows(SDL_Renderer* renderer, SDL_Surface* surface) {
    using L=VillageLight;
    L light(renderer);
    struct Shade { int pixels=0,depth=0,offset=0,center=0; };
    const auto sample=[&](L::Figure figure,float zoom=1,float lift=0) {
        SDL_SetRenderDrawColor(renderer,180,200,220,255);
        SDL_RenderClear(renderer);
        light.figureShadow({160,100},zoom,figure,false,lift);
        SDL_FlushRenderer(renderer);
        Shade result;
        for (int dy=-16;dy<64;++dy) for (int dx=-120;dx<120;++dx) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(surface,160+dx,100+dy,&r,&g,&b,&a),"Read figure shadow");
            if (dx==0 && dy==0) result.center=200-g;
            if (g>=190) continue;
            ++result.pixels;
            result.offset+=dx;
            result.depth=std::max(result.depth,dy);
        }
        return result;
    };
    for (int i=0;i<=L::Scout;++i) {
        const auto figure=static_cast<L::Figure>(i);
        const auto shade=sample(figure);
        require(shade.pixels>135 && shade.depth>=10,"Every figure has a visible noon shadow");
        require(sample(figure,.1f).pixels>=3,"Even at distant zoom a contact shadow remains");
    }
    const auto flower=sample(L::Flower);
    require(flower.center>60 && sample(L::Brummfels).pixels>flower.pixels*1.5f,
            "The hero stays grounded and the golem casts a larger silhouette");
    const auto jump=sample(L::Flower,1,38);
    require(jump.depth>flower.depth+10 && jump.center==0,
            "Jumping moves both layers of the shadow away from the launch point");
    require(sample(L::Bee).center==0 && sample(L::Bee,1,12).depth>sample(L::Bee).depth,
            "Flying units have one displaced shadow following altitude");
    DayCycle clock;
    clock.advance(DayCycle::period*5/24);
    light.sky=clock.light();
    require(sample(L::Shield).offset<-1000,"The shield knight casts west in the evening");
    clock.advance(DayCycle::period*14/24);
    light.sky=clock.light();
    require(sample(L::Shield).offset>1000,"The shield knight casts east in the morning");
    light.sky.strength=0;
    require(sample(L::Builder).center>60 && sample(L::Trader).center>60,
            "Builders and merchants retain ground contact through twilight");
}

static void checkBuildingShadows(SDL_Renderer* renderer, SDL_Surface* surface) {
    StrategySprites::Atlas atlas(renderer);
    TileModel terrain({},+[](int,int){return Biome::GRASS;});
    const auto foot=TileModel::tileToWorld(64,64);
    const float groundY=foot.y-terrain.getElevationAtWorld(foot.x,foot.y);
    const auto shadow=[&](Campaign::Kind kind,bool enemy,int zoom,int x,int y,Daylight sky={}) {
        const Camera camera{static_cast<float>(zoom),x-foot.x*zoom,y-groundY*zoom};
        SDL_SetRenderDrawColor(renderer,180,200,220,255);
        SDL_RenderClear(renderer);
        atlas.drawBuildingShadow(renderer,terrain,camera,kind,enemy,foot,1,sky);
        SDL_FlushRenderer(renderer);
        std::set<std::pair<int,int>> mask;
        for (int dy=0;dy<50*zoom;++dy) for (int dx=-64*zoom;dx<64*zoom;++dx) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(surface,x+dx,y+dy,&r,&g,&b,&a),"Read building shadow");
            if (g>=195) continue;
            require(r>0 && r<g && g<b,"Translucent shadows keep the ground color visible");
            mask.emplace(dy,dx);
        }
        return mask;
    };
    for (auto kind : {Campaign::Hall,Campaign::Workshop,Campaign::Mine,Campaign::Tower,Campaign::Depot}) {
        // The two factions have different roofs and flags. Pan each silhouette independently.
        for (bool enemy : {false,true}) {
            const auto mask=shadow(kind,enemy,1,160,100);
            require(mask.contains({0,0}) && mask.size()>120,"The shadow meets the foundation");
            require(mask==shadow(kind,enemy,1,423,260),"The shadow follows the building through a camera pan");
            const auto enlarged=shadow(kind,enemy,2,400,200);
            require(enlarged.size()>3*mask.size() && enlarged.size()<5*mask.size(),"Shadow scales with the building");
        }
    }
    DayCycle clock;
    clock.advance(DayCycle::period*5/24);
    const auto evening=shadow(Campaign::Hall,false,1,160,100,clock.light());
    clock.advance(DayCycle::period*14/24);
    const auto morning=shadow(Campaign::Hall,false,1,160,100,clock.light());
    const auto offset=[](const auto& pixels) {
        int sum=0;
        for (auto [y,x]:pixels) sum+=x;
        return sum;
    };
    require(offset(evening)<-1000 && offset(morning)>1000,"The hall casts onto opposite sides of its base");
    const auto mine=shadow(Campaign::Mine,false,1,160,100);
    const auto tower=shadow(Campaign::Tower,false,1,160,100);
    require(tower.rbegin()->first>mine.rbegin()->first && tower.rbegin()->second>0,
            "The tower flag casts further down and right than the mine");
    require(shadow(Campaign::Worker,false,1,160,100).empty(),"Troops keep their own ground shadows");
}

static void checkHealthBars(SDL_Renderer* renderer) {
    using StrategySprites::HealthTone;
    StrategySprites::Atlas atlas(renderer);
    struct Row { int runs=0, pixels=0; };
    const auto sample=[&](HealthTone tone, SDL_Color face, int hp, int capacity, float zoom, int y) {
        SDL_SetRenderDrawColor(renderer,27,42,45,255);
        SDL_RenderClear(renderer);
        atlas.drawHealth(renderer,{150,48},zoom,hp,capacity,tone);
        const SDL_Rect region{0,y,300,1};
        auto* row=SDL_RenderReadPixels(renderer,&region);
        require(row!=nullptr,"Read the center of the health gauge");
        Row result;
        bool previous=false;
        for (int x=0;x<row->w;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(row,x,0,&r,&g,&b,&a),"Read a health pixel");
            const bool filled=r==face.r && g==face.g && b==face.b;
            result.runs+=filled && !previous;
            result.pixels+=filled;
            previous=filled;
        }
        SDL_DestroySurface(row);
        return result;
    };
    // Each colored run is a heart or one surviving hit point.
    constexpr SDL_Color green{78,213,150,255}, red{246,93,98,255}, gold{251,215,109,255};
    for (int hp=1;hp<=5;++hp)
        require(sample(HealthTone::Friendly,green,hp,5,1,43).runs==hp+1,"One green segment per remaining hit");
    require(sample(HealthTone::Hostile,red,10,10,2,38).runs==11,"Ten visible segments for Brummfels");
    require(sample(HealthTone::Gold,gold,7,9,1.3f,43).runs==8,"Targeting preserves lost health at fractional zoom");
    require(sample(HealthTone::Hostile,red,0,5,1,43).pixels==0,"No heart on a defeated unit");
    const auto low=sample(HealthTone::Hostile,red,1,220,0.5f,46);
    const auto full=sample(HealthTone::Hostile,red,220,220,0.5f,46);
    require(low.pixels==1 && full.runs==1 && full.pixels>10,"Even the last point remains visible in map view");
    const auto half=sample(HealthTone::Friendly,green,110,220,1,43);
    require(half.runs==2 && half.pixels<sample(HealthTone::Friendly,green,220,220,1,43).pixels,
            "The campaign gauge has a continuous, proportional fill");
}

static void checkMineEntrance(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel terrain({},+[](int,int){return Biome::GRASS;});
    StrategySprites::Atlas atlas(renderer);
    constexpr int cx=400,cy=280;
    for (int tile:{64,141}) for (int turn:{-1,0,1}) {
        const int row=tile==64 ? 64 : 76;
        const auto mine=TileModel::tileToWorld(tile,row);
        const auto station=TileModel::tileToWorld(tile+5+3*turn,row+5-3*turn);
        MineRail rail;
        require(rail.build(renderer,terrain,MineRoute::plan(terrain,{},mine,station)),"Plan a mine entrance");
        for (auto kind : {Campaign::Mine,Campaign::Depot}) {
            const auto foot=kind==Campaign::Mine ? mine : station;
            const float floor=foot.y-terrain.getElevationAtWorld(foot.x,foot.y);
            const auto cart=rail.pose({kind==Campaign::Mine ? 0.f : 1.f,1});
            require(cart.depth>foot.y && std::abs(cart.point.y-floor-2)<.05f &&
                    std::abs(cart.point.x-foot.x)<.05f && cart.cell%32==16,
                    "The cart aligns in the doorway even just before a bend");
            constexpr float zoom=4;
            const Camera camera{zoom,cx-foot.x*zoom,cy-floor*zoom};
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);
            rail.drawTrack(renderer,camera,1);
            Campaign::Entity sprite{};
            sprite.kind=kind;
            sprite.enemy=tile!=64;
            UnitMotion motion;
            motion.level=turn==-1 ? 1 : turn==0 ? 10 : 20;
            atlas.draw(renderer,sprite,{cx,cy},2*zoom,{255,255,255,255},motion);
            SDL_RenderPresent(renderer);
            for (int side:{-3,3}) for (int y=cy-4;y<cy+4;++y) for (int x=0;x<4;++x) {
                Uint8 r,g,b,a;
                require(SDL_ReadSurfacePixel(surface,cx+4*side+x,y,&r,&g,&b,&a) && r==170 && g==174 && b==175,
                        "Both steel rails meet the drawn entrance rails without a gap or sideways step");
            }
        }
    }
}

static void checkCartBends(SDL_Renderer* renderer, SDL_Surface* surface) {
    MineRail::CartSheets carts{"assets/mine_cart.png"};
    std::set<SDL_Texture*> variants;
    for (int level=1;level<=BuildingLevels::maximum;++level) {
        auto* sheet=carts.get(renderer,level);
        require(sheet && sheet->w==256 && sheet->h==544 && variants.insert(sheet).second,
                "Each mine level loads a separate sheet for all angles, loads and wheels");
    }
    require(carts.get(renderer,0)==carts.get(renderer,1) && carts.get(renderer,BuildingLevels::maximum+1)==carts.get(renderer,1),
            "An invalid level falls back to the starting cart");
    // The pond forces a change from end-on through a diagonal to broadside.
    TileModel shore({},+[](int x,int y) {
        return x==67 && y>=63 && y<=65 ? Biome::SHALLOW_WATER : Biome::GRASS;
    });
    const auto mine=TileModel::tileToWorld(64,64);
    MineRail rail;
    require(rail.build(renderer,shore,MineRoute::plan(shore,{},mine,TileModel::tileToWorld(70,64))),
            "Build the curved mine railway");
    const Camera camera{1,160-mine.x,160-mine.y};
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    rail.drawTrack(renderer,camera,1);
    SDL_RenderPresent(renderer);
    const auto onSteel=[&](SDL_FPoint p) {
        const int x=static_cast<int>(std::round(p.x+camera.offsetX));
        const int y=static_cast<int>(std::round(p.y+camera.offsetY));
        for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) {
            Uint8 r,g,b,a;
            if (SDL_ReadSurfacePixel(surface,x+dx,y+dy,&r,&g,&b,&a) && r==170 && g==174 && b==175)
                return true;
        }
        return false;
    };
    auto last=rail.pose({0,1});
    std::set<int> views;
    bool differentAxles=false;
    for (int i=0;i<=1024;++i) {
        const float t=i/1024.f;
        const auto full=rail.pose({t,1}), empty=rail.pose({t,0});
        for (const auto p : full.contacts) require(onSteel(p),"Every wheel follows the rendered rail around the pond");
        for (int axle : {0,2}) {
            const auto a=full.contacts[axle], b=full.contacts[axle+1];
            require(std::abs(std::hypot(a.x-b.x,a.y-b.y)-6)<0.01f,"Keep the track gauge on both axles");
        }
        require(full.cell>=96 && full.cell<128 && empty.cell==full.cell-96 && empty.wheels==full.wheels,
                "Loading ore does not flip the wagon or reset the wheels");
        const int turn=std::abs(full.cell-last.cell);
        require(turn<=1 || turn==31,"No skipped intermediate cart angles at a bend or a wraparound");
        require(std::hypot(full.point.x-last.point.x,full.point.y-last.point.y)<0.4f,
                "The wagon advances continuously between half-pixel rail samples");
        differentAxles|=full.wheels[0]/4!=full.wheels[1]/4;
        views.insert(full.cell);
        last=full;
    }
    require(differentAxles,"Each axle turns as it reaches the curve");
    require(views.size()>=17,"The route covers the complete turn between end-on and side views");
}

static void checkMinecarts(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    TileScene scene(renderer,scenes,Selection{});
    const auto hud=VillagePanel::layout(surface->w,surface->h);
    std::array<std::set<std::pair<int,Uint8>>,3> steel;
    int tick=0;
    constexpr int cycle=static_cast<int>(VillageEconomy::deliverySeconds*60);
    constexpr int loaded=cycle/10+1, arrival=cycle-1, returning=cycle+cycle*23/100;
    for (int frame : {loaded,cycle*55/100,arrival,returning}) {
        for (;tick<frame;++tick) scene.update(1.0/60);
        for (int base=0;base<3;++base) {
            const auto tab=hud.village(base);
            for (auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_EVENT_MOUSE_BUTTON_UP}) {
                SDL_Event event{};
                event.type=type;
                event.button.button=SDL_BUTTON_LEFT;
                event.button.down=type==SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.x=tab.x+tab.w/2;
                event.button.y=tab.y+tab.h/2;
                scene.handleEvent(event);
            }
            scene.render(60);
            SDL_RenderPresent(renderer);
            // Isolate the rails, tub rim and ore highlights inside this village.
            int fixed=0, shaded=0, rim=0, cargo=0, sumX=0;
            for (int y=surface->h/2-40;y<surface->h/2+96;++y) for (int dx=-130;dx<=130;++dx) {
                Uint8 r,g,b,a;
                const int x=surface->w/2+dx;
                require(SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a),"Read mine railway");
                // The rail highlight keeps its slight blue tint in the building shadows.
                const bool dim=r>=110 && r<=135 && g-r>=2 && g-r<=4 && b>=g && b<=g+1;
                if ((r==170 && g==174 && b==175) || dim) {
                    shaded+=dim;
                    const std::pair pixel{y*surface->w+x,r};
                    if (frame==loaded) steel[base].insert(pixel);
                    fixed+=steel[base].contains(pixel);
                }
                if (r==219 && g==204 && b==176) { ++rim; sumX+=dx; }
                if (r==255 && g==246 && b==177) ++cargo;
            }
            require(fixed>400,"Each village keeps its rails in place while the cart moves");
            require(shaded>50,"Standing buildings shade a section of each village railway");
            require(rim>=10 && (frame==returning ? cargo==0 : cargo>=6),"Only the outward trip carries ore");
            const int cartX=sumX/rim;
            if (frame==loaded) require(cartX<-80,"Load by the mine");
            else if (frame==arrival) require(cartX>70,"Reach the local depot");
            else require(std::abs(cartX)<25,"Cross in front of the tower in both directions");
        }
    }
}

static void clickVillage(TileScene& scene, SDL_Surface* surface, SDL_FRect box, bool touch) {
    const float x=box.x+box.w/2, y=box.y+box.h/2;
    for (bool down : {true,false}) {
        SDL_Event e{};
        if (touch) {
            e.type=down?SDL_EVENT_FINGER_DOWN:SDL_EVENT_FINGER_UP;
            e.tfinger.fingerID=1;
            e.tfinger.x=x/surface->w;
            e.tfinger.y=y/surface->h;
        } else {
            e.type=down?SDL_EVENT_MOUSE_BUTTON_DOWN:SDL_EVENT_MOUSE_BUTTON_UP;
            e.button.button=SDL_BUTTON_LEFT;
            e.button.down=down;
            e.button.x=x;
            e.button.y=y;
        }
        scene.handleEvent(e);
    }
}

// Match only the opaque sprite pixels, so terrain or wardrobe changes cannot
// accidentally count as a selection marker. These interaction tests use zoom 1.
static std::vector<SDL_FPoint> commandMarkers(SDL_Surface* surface,bool eyes=false) {
    const SDL_Rect region=eyes?SDL_Rect{18,16,14,11}:SDL_Rect{0,16,15,10};
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet(
        IMG_Load(getAssetPath("assets/command.png").c_str()),SDL_DestroySurface);
    require(sheet!=nullptr,"Load the command marker atlas");
    struct Pixel { int x,y; Uint8 r,g,b; };
    std::vector<Pixel> pattern;
    for (int y=0;y<region.h;++y) for (int x=0;x<region.w;++x) {
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(sheet.get(),region.x+x,region.y+y,&r,&g,&b,&a),"Read marker sprite");
        if (a==255) pattern.push_back({x,y,r,g,b});
    }
    require(!pattern.empty(),"The marker must have visible ink");
    std::vector<SDL_FPoint> result;
    for (int y=0;y<=surface->h-region.h;++y) for (int x=0;x<=surface->w-region.w;++x) {
        if (std::all_of(pattern.begin(),pattern.end(),[&](Pixel p) {
            Uint8 r,g,b,a;
            return SDL_ReadSurfacePixel(surface,x+p.x,y+p.y,&r,&g,&b,&a) && p.r==r && p.g==g && p.b==b;
        })) result.push_back({x+region.w*.5f,y+region.h*.5f});
    }
    return result;
}

static void checkCameraPan(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    TileScene scene(renderer,scenes,{});
    const auto key=[&](SDL_Scancode code,bool down) {
        SDL_Event event{};
        event.type=down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode=code;
        event.key.down=down;
        scene.handleEvent(event);
    };
    // Measure the selected hero's arrow in the rendered scene, including camera follow.
    const auto marker=[&] {
        scene.render(60);
        SDL_RenderPresent(renderer);
        const auto arrows=commandMarkers(surface);
        require(arrows.size()==1,"The selected hero stays in view during this short pan");
        return arrows.front();
    };
    const auto near=[&](SDL_FPoint start,float dx,float dy) {
        const auto p=marker();
        return std::abs(p.x-start.x-dx)<=1 && std::abs(p.y-start.y-dy)<=1;
    };
    scene.update(1./60);
    const auto home=marker();
    key(SDL_SCANCODE_D,true);
    for (int i=0;i<12;++i) scene.update(1./60);
    require(near(home,-96,0),"Holding D pans right without relying on key repeat");
    key(SDL_SCANCODE_A,true);
    scene.update(.1);
    require(near(home,-96,0),"Opposing camera directions cancel");
    key(SDL_SCANCODE_D,false);
    key(SDL_SCANCODE_W,true);
    scene.update(.1);
    require(near(home,-62,34),"Diagonal panning has the same speed as horizontal panning");
    key(SDL_SCANCODE_A,false);
    key(SDL_SCANCODE_W,false);
    scene.update(.1);
    require(near(home,-62,34),"Releasing WASD leaves the camera in place");
    const auto hud=VillagePanel::layout(surface->w,surface->h);
    clickVillage(scene,surface,hud.village(0),false);
    require(near(home,0,0),"Returning home finds the hero at the original position");
    clickVillage(scene,surface,hud.menu(),false);
    clickVillage(scene,surface,hud.trade(),false);
    clickVillage(scene,surface,hud.route(0),false);
    const auto followed=marker();
    key(SDL_SCANCODE_S,true);
    scene.update(.1);
    require(near(followed,0,-48),"Manual panning releases merchant tracking");
    SDL_Event lost{};
    lost.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    scene.handleEvent(lost);
    scene.update(.1);
    require(near(followed,0,-48),"Losing focus stops a held camera key");

    clickVillage(scene,surface,hud.village(0),false);
    for (bool down:{true,false}) {
        SDL_Event order{};
        order.type=down?SDL_EVENT_MOUSE_BUTTON_DOWN:SDL_EVENT_MOUSE_BUTTON_UP;
        order.button.button=SDL_BUTTON_RIGHT;
        order.button.x=surface->w*.5f;
        order.button.y=surface->h*.48f-65;
        scene.handleEvent(order);
    }
    for (int i=0;i<68;++i) scene.update(.05);
    SDL_Event move{};
    move.type=SDL_EVENT_MOUSE_MOTION;
    move.motion.x=move.motion.y=1;
    scene.handleEvent(move);
    marker();
    const auto eyes=commandMarkers(surface,true);
    require(eyes.size()==1,"The hall hides the hero but leaves an eye visible");
    const SDL_FRect eye{eyes.front().x,eyes.front().y,0,0};
    SDL_SetModState(SDL_KMOD_SHIFT);
    clickVillage(scene,surface,eye,false);
    SDL_SetModState(SDL_KMOD_NONE);
    scene.render(60);
    SDL_RenderPresent(renderer);
    require(commandMarkers(surface).empty() && !scene.handlesEscape(),
            "Shift-clicking the eye deselects the hero without opening the building");
    clickVillage(scene,surface,eye,true);
    marker();
    require(!scene.handlesEscape(),"Touch selects a hidden unit before its covering building");
}

static void checkBuilderControls(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    const auto folder=std::filesystem::temp_directory_path()/("builder-test-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(folder),"Isolate builder movement tests from player saves");
    scenes.villageDirectory=folder;
    const auto file=folder/"village-0.sav";
    const auto seed=[&]() {
        std::ofstream out(file);
        out<<"VILLAGE1 0 0\n600\n";
        VillageTrade{}.write(out);
        out<<"0 1\n";
    };
    seed();
    const auto hud=VillagePanel::layout(surface->w,surface->h);
    auto scene=std::make_unique<TileScene>(renderer,scenes,Selection{});
    const auto click=[&](SDL_FRect box, bool touch=false){clickVillage(*scene,surface,box,touch);};
    const auto markers=[&](int ticks) {
        for (int i=0;i<ticks;++i) scene->update(.05);
        scene->render(60);
        SDL_RenderPresent(renderer);
        return commandMarkers(surface);
    };
    const auto build=[&](int option,SDL_FRect site) {
        click(hud.menu());
        click(hud.build());
        click(hud.option(option));
        click(site);
    };
    build(3,{820,584,0,0});
    const auto mouse=[&](SDL_EventType type, Uint8 button, float x,float y) {
        SDL_Event e{};
        e.type=type;
        if (type==SDL_EVENT_MOUSE_MOTION) {
            e.motion.x=x;
            e.motion.y=y;
        } else {
            e.button.button=button;
            e.button.x=x;
            e.button.y=y;
        }
        scene->handleEvent(e);
    };
    markers(1);
    click({792,577,0,0});
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_BUTTON_RIGHT,700,550);
    mouse(SDL_EVENT_MOUSE_BUTTON_UP,SDL_BUTTON_RIGHT,700,550);
    const auto single=markers(60);
    require(single.size()==1 && std::abs(single.front().x-700)<1 && std::abs(single.front().y-500)<1,
            "A right-click moves just the selected builder, keeping its marker at the destination");
    SDL_SetModState(SDL_KMOD_SHIFT);
    click({824,577,0,0});
    SDL_SetModState(SDL_KMOD_NONE);
    require(markers(0).size()==2,"Shift adds a second builder from the hut");
    const auto hall=StrategySprites::Atlas(renderer).spriteBounds(Campaign::Hall,false,
        {surface->w*.5f,surface->h*.48f-26},2);
    mouse(SDL_EVENT_MOUSE_MOTION,0,hall.x+hall.w/2,hall.y+hall.h/2);
    scene->render(60);
    click(hud.actions(hall,surface->w,surface->h,1.f).info);
    require(markers(0).empty(),"Building info still opens when builders are selected");
    click(UpgradeMenu(surface->w,surface->h,6).close());
    click(hud.village(0)); // Restore the original camera after the info panel centered the hall.
    require(markers(0).size()==2,"Closing building info preserves the selected pair");
    click({740,470,0,0},true);
    for (int i=0;i<12;++i) scene->update(.05);
    scene.reset();
    scene=std::make_unique<TileScene>(renderer,scenes,Selection{});
    for (int i=0;i<110;++i) scene->update(.05);
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_BUTTON_LEFT,688,436);
    mouse(SDL_EVENT_MOUSE_MOTION,SDL_BUTTON_LEFT,788,486);
    mouse(SDL_EVENT_MOUSE_BUTTON_UP,SDL_BUTTON_LEFT,788,486);
    const auto pair=markers(0);
    require(pair.size()==2 && std::abs(pair[0].x-720)<1 && std::abs(pair[1].x-760)<1,
            "A box selects both builders after they resume the touch order in formation across a reload");
    SDL_SetModState(SDL_KMOD_CTRL);
    click({455,475,0,0});
    SDL_SetModState(SDL_KMOD_NONE);
    click({645,602,0,0});
    const auto mixed=markers(156);
    require(mixed.size()==3 && std::all_of(mixed.begin(),mixed.end(),[](auto p){
        return std::abs(p.x-645)<22 && p.y>510 && p.y<580;
    }),"The hero and both builders advance together after a left-click order");
    click({665,570,0,0},true);
    require(markers(0).size()==2,"Tapping a builder toggles only that builder in a mixed group");
    click(hud.village(1));
    click({surface->w*.5f,surface->h*.48f-52,0,0});
    click(hud.village(0));
    const auto attack=markers(36);
    require(attack.size()==2 && std::any_of(attack.begin(),attack.end(),[](auto p){
        return std::abs(p.x-645)<1 && std::abs(p.y-568)<1;
    }) && std::any_of(attack.begin(),attack.end(),[](auto p){return p.x>690;}),
            "A mixed attack order sends the hero forward while the builder holds position");
    scene.reset();

    // The poplar south-east of the hut blocks a watchtower until the workers clear it.
    seed();
    scene=std::make_unique<TileScene>(renderer,scenes,Selection{});
    build(3,{820,584,0,0});
    markers(1);
    const SDL_FRect site{872,668,0,0};
    build(1,site);
    markers(1);
    SDL_Event esc{};
    esc.type=SDL_EVENT_KEY_DOWN;
    esc.key.scancode=SDL_SCANCODE_ESCAPE;
    scene->handleEvent(esc);
    click({792,577,0,0});
    SDL_SetModState(SDL_KMOD_SHIFT);
    click({824,577,0,0});
    SDL_SetModState(SDL_KMOD_NONE);
    click({873,648,0,0},true);
    markers(63);
    const auto saved=[&](int sites,int hits) {
        scene.reset();
        std::ifstream in(file);
        std::string tag;
        int seedId,count,trees,id,progress;
        require(in>>tag>>seedId>>count && count==sites,"Only cleared building sites can be purchased");
        while (in>>tag && tag!="WOODLAND1") {}
        require(in>>trees>>id>>progress && trees==1 && progress==hits,
                "The two workers share one tree and resume the same cuts");
    };
    saved(1,2);
    scene=std::make_unique<TileScene>(renderer,scenes,Selection{});
    markers(31);
    click({852,655,0,0});
    SDL_SetModState(SDL_KMOD_SHIFT);
    click({891,655,0,0});
    SDL_SetModState(SDL_KMOD_NONE);
    click({912,556,0,0});
    markers(67);
    build(1,site);
    saved(2,3);
    require(std::filesystem::remove(file) && std::filesystem::remove(folder),"Clean up the builder movement save");
}

static void checkConstruction(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    const auto folder=std::filesystem::temp_directory_path()/("village-test-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(folder),"Create isolated village save directory");
    scenes.villageDirectory=folder;
    auto scene=std::make_unique<TileScene>(renderer,scenes,Selection{});
    const auto hud=VillagePanel::layout(surface->w,surface->h);
    const auto click=[&](SDL_FRect box, bool touch=false) { clickVillage(*scene,surface,box,touch); };
    struct View { int right=0, left=0, rim=0, cargo=0, valid=0, blocked=0; };
    const auto view=[&](int ticks) {
        for (int i=0;i<ticks;++i) scene->update(1.0/60);
        scene->render(60);
        SDL_RenderPresent(renderer);
        View v;
        for (int y=265;y<690;++y) for (int x=140;x<950;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a),"Read construction frame");
            v.valid+=r==136 && g==255 && b==177;
            v.blocked+=r==255 && g==119 && b==109;
            if (y<440) continue;
            const bool steel=r==170 && g==174 && b==175;
            v.left+=x<398 && steel;
            if (x<690) continue;
            v.right+=steel;
            v.rim+=r==219 && g==204 && b==176;
            v.cargo+=r==255 && g==246 && b==177;
        }
        return v;
    };
    const SDL_FRect east{820,584,0,0}, west{245,565,0,0};
    click(hud.menu());
    click(hud.build());
    click(hud.option(0));
    click(east);
    auto poor=view(84);
    require(poor.blocked>100 && poor.right<50,"No credit and no track before the home mine has earned the cost");
    view(642);
    click({552,385,0,0});
    require(view(0).blocked>80,"The hall cannot be built over");
    SDL_Event move{};
    move.type=SDL_EVENT_MOUSE_MOTION;
    move.motion.x=east.x;
    move.motion.y=east.y;
    scene->handleEvent(move);
    require(view(0).valid>200,"A dotted route previews the site before spending the first 25 ore");
    click(east);
    const auto laying=view(65);
    require(laying.right>100 && !laying.rim,"Sleepers extend from the new mine before the first cart");
    const auto first=view(150);
    require(first.right>laying.right+75 && first.rim>=10 && first.cargo>=6,"The new mine dispatches its own loaded cart");
    view(1009);
    click(hud.menu(),true);
    click(hud.build(),true);
    click(hud.option(0),true);
    click(west,true);
    const auto preview=view(0);
    require(preview.valid>250 && preview.left<30,"First tap only surveys the next railway");
    click(west,true);
    const auto both=view(120);
    require(both.left>250 && both.right>250,"Second tap lays the western track without removing the eastern line");
    click(hud.menu());
    click(hud.build());
    click(hud.option(1));
    click({480,584,0,0});
    require(view(0).blocked>80,"Building a tower cannot obstruct a track that is being laid");
    click(hud.menu());
    click(hud.build());
    require(!view(0).blocked,"Cancel clears the placement preview");
    const auto current=view(0);
    scene.reset();
    {
        std::ifstream saved(folder/"village-0.sav");
        std::string version;
        require(saved>>version && version=="VILLAGE6","Remember the expanded terrain on reload");
    }
    scene=std::make_unique<TileScene>(renderer,scenes,Selection{});
    const auto restored=view(0);
    require(restored.left==current.left && restored.right==current.right &&
            restored.cargo==current.cargo && restored.rim==current.rim,
            "Revisiting a village restores the added mines, railway construction and cart loads");
    scene.reset();
    require(std::filesystem::remove(folder/"village-0.sav") && std::filesystem::remove(folder),
            "Closing the village twice leaves a single economic save");
}

static void checkUpgradeControls(SDL_Renderer* renderer, SDL_Surface* surface) {
    using U=VillageUpgrades;
    SceneManager scenes;
    scenes.villageDirectory=std::filesystem::temp_directory_path()/("levels-test-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(scenes.villageDirectory),"Isolate upgrade tests from player saves");
    const auto file=scenes.villageDirectory/"village-0.sav";
    {
        std::ofstream out(file);
        out<<"VILLAGE1 0 0\n600\n";
        VillageTrade{}.write(out);
        out<<"0 1\n";
    }
    const int w=surface->w,h=surface->h;
    const auto hud=VillagePanel::layout(w,h);
    const UpgradeMenu team(w,h,7), village(w,h,6), trade(w,h,6);
    const auto visit=[&](bool first) {
        TileScene scene(renderer,scenes,{});
        const auto press=[&](SDL_FRect box,bool touch=false){clickVillage(scene,surface,box,touch);};
        if (first) {
            press(hud.menu());
            press(hud.build());
            press(hud.option(1));
            press({820,584,0,0});
        }
        press(hud.menu(),true);
        press(hud.workshop(),true);
        require(scene.handlesEscape(),"Escape belongs to the upgrade menu");
        press(team.buy());
        press(team.buy(),true);
        press(team.buy());
        scene.render(60);
        SDL_RenderPresent(renderer);
        const auto buy=team.buy();
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(surface,int(buy.x+5),int(buy.y+buy.h-2),&r,&g,&b,&a) &&
                r==255 && g==202 && b==99,"The third level replaces the buy action with the max-level indicator");
        if (first) {
            press(team.item(5),true);
            press(team.buy());
            press(team.tab(U::Village));
            press(village.item(Campaign::Depot));
            press(village.buy());
            press(village.item(5));
            press(village.buy(),true);
            press(village.tab(U::Trade));
            press(trade.item(1));
            press(trade.buy());
            press(trade.item(2));
            press(trade.buy());
        }
        SDL_Event escape{};
        escape.type=SDL_EVENT_KEY_DOWN;
        escape.key.scancode=SDL_SCANCODE_ESCAPE;
        scene.handleEvent(escape);
        require(!scene.handlesEscape(),"Escape closes the menu and restores controls");
    };
    for (bool first : {true,false}) {
        visit(first);
        std::ifstream in(file);
        std::string line;
        require(std::getline(in,line) && line=="VILLAGE5 0 1 -1" && std::getline(in,line) &&
                std::getline(in,line) && line=="7 3 1 1 1 1 2 1" &&
                std::getline(in,line) && line=="6 1 1 1 1 2 2" &&
                std::getline(in,line) && line=="6 1 2 1 1 1 1" &&
                std::getline(in,line) && std::getline(in,line) && line=="265",
                "Old save, taps, depot, added tower, route locks, max-level cap and ore survive reopening");
    }
    {
        TileScene scene(renderer,scenes,{});
        const auto key=[&](SDL_Scancode code,bool repeat=false) {
            SDL_Event event{};
            event.type=SDL_EVENT_KEY_DOWN;
            event.key.scancode=code;
            event.key.repeat=repeat;
            scene.handleEvent(event);
        };
        const auto click=[&](SDL_FRect box,bool touch=false){clickVillage(scene,surface,box,touch);};
        const auto move=[&](SDL_FRect box) {
            SDL_Event motion{};
            motion.type=SDL_EVENT_MOUSE_MOTION;
            motion.motion.x=box.x+box.w/2;
            motion.motion.y=box.y+box.h/2;
            scene.handleEvent(motion);
            scene.render(60);
            SDL_RenderPresent(renderer);
        };
        click(hud.menu(),true);
        require(scene.handlesEscape(),"The village menu opens on a tap");
        click(hud.menu());
        require(!scene.handlesEscape(),"The menu button closes the dropdown");
        click(hud.menu());
        key(SDL_SCANCODE_ESCAPE);
        require(!scene.handlesEscape(),"Escape dismisses the dropdown");
        click(hud.menu());
        click({12,220,0,0});
        require(!scene.handlesEscape(),"Clicking outside dismisses the dropdown");
        click(hud.menu(),true);
        click(hud.levels(),true);
        require(scene.handlesEscape(),"The village entry opens the building list");
        click(village.close());
        require(!scene.handlesEscape(),"Closing a panel does not leave a hidden menu open");
        key(SDL_SCANCODE_B);
        key(SDL_SCANCODE_B,true);
        require(scene.handlesEscape(),"Repeating B must not flicker or dismiss the construction menu");
        click(hud.option(3));
        require(scene.handlesEscape(),"The fourth construction choice enters hut placement");
        key(SDL_SCANCODE_ESCAPE);
        require(!scene.handlesEscape(),"Escape cancels hut placement");
        key(SDL_SCANCODE_J);
        require(scene.handlesEscape(),"J opens trade");
        key(SDL_SCANCODE_K);
        click(team.close(),true);
        require(!scene.handlesEscape(),"K replaces trade with a touch-dismissible barracks");
        key(SDL_SCANCODE_G);
        click(village.buy());
        key(SDL_SCANCODE_G);
        require(!scene.handlesEscape(),"The village shortcut opens and closes the building list");
        const auto defaults=scenes.settings.shortcuts;
        constexpr std::array bindings{SDL_SCANCODE_N,SDL_SCANCODE_H,SDL_SCANCODE_T,SDL_SCANCODE_1};
        for (int i=0;i<4;++i) {
            require(scenes.settings.bind(4+i,bindings[i]),"Assign a custom shortcut");
            key(defaults[i]);
            require(!scene.handlesEscape(),"An unbound shortcut no longer opens a panel");
            key(bindings[i]);
            require(scene.handlesEscape(),"A custom shortcut opens its panel");
            key(bindings[i]);
            require(!scene.handlesEscape(),"A custom shortcut closes its panel");
        }
        StrategySprites::Atlas atlas(renderer);
        const auto hall=atlas.spriteBounds(Campaign::Hall,false,{w*.5f,h*.48f-26},2);
        const auto actions=hud.actions(hall,w,h,1.f);
        click(hud.village(0));
        move(hall);
        move(actions.info);
        click(actions.info);
        require(scene.handlesEscape(),"Moving from a building to Info opens its detail card");
        click(village.close());
        click(hud.village(0));
        move(hall);
        const auto wheel=[&](float steps) {
            SDL_Event e{};
            e.type=SDL_EVENT_MOUSE_WHEEL;
            e.wheel.mouse_x=hall.x+hall.w/2;
            e.wheel.mouse_y=hall.y+hall.h/2;
            e.wheel.y=steps;
            scene.handleEvent(e);
        };
        wheel(-9);
        const float zoom=std::pow(1.1f,-9.f);
        const SDL_FRect small{hall.x+hall.w*(1-zoom)/2,hall.y+hall.h*(1-zoom)/2,hall.w*zoom,hall.h*zoom};
        const auto compact=hud.actions(small,w,h,zoom);
        require(compact.info.w<actions.info.w && compact.upgrade.h<actions.upgrade.h,
                "Both hover actions shrink with the building");
        scene.render(60);
        SDL_RenderPresent(renderer);
        Uint8 r,g,b,a;
        require(SDL_ReadSurfacePixel(surface,int(compact.info.x+3),int(compact.info.y+3),&r,&g,&b,&a)
                && r==22 && g==28 && b==47,"Scrolling updates the hover buttons without moving the mouse");
        move(compact.upgrade);
        wheel(9);
        move(hall);
        wheel(-9);
        click(compact.upgrade); // No intervening render after the last wheel event.
        require(!scene.handlesEscape(),"An affordable hover upgrade stays in the scene");
        click(hall,true);
        require(scene.handlesEscape(),"A tap opens building details without a mouse hover");
    }
    {
        std::ifstream in(file);
        std::string line;
        require(std::getline(in,line) && std::getline(in,line) && std::getline(in,line) &&
                std::getline(in,line) && line=="6 3 1 1 1 2 2" && std::getline(in,line) &&
                std::getline(in,line) && std::getline(in,line) && line=="85",
                "G and a direct hover upgrade each raise the hall one level and deduct their own price");
    }
    require(std::filesystem::remove(file) && std::filesystem::remove(scenes.villageDirectory),"Remove isolated upgrade save");
    {
        SceneManager local;
        TileScene region(renderer,local,Selection{true,112,64,{62,140,60,255}});
        require(local.settings.bind(4+GameSettings::Map,SDL_SCANCODE_P),"Rebind the tactical map");
        for (auto code : {SDL_SCANCODE_M,SDL_SCANCODE_P,SDL_SCANCODE_M,SDL_SCANCODE_P}) {
            SDL_Event e{};
            e.type=SDL_EVENT_KEY_DOWN;
            e.key.scancode=code;
            const bool before=region.handlesEscape();
            region.handleEvent(e);
            require(region.handlesEscape()==(code==SDL_SCANCODE_P ? !before : before),
                    "Only the assigned map key toggles the regional overview");
        }
    }
    for (auto size : {Point{375,640},Point{640,360},Point{960,540}}) {
        const auto bar=VillagePanel::layout(size.x,size.y);
        const UpgradeMenu many(size.x,size.y,11);
        const auto actions=bar.actions({size.x-15.f,4,50,50},size.x,size.y,12.5f);
        const auto far=bar.actions({0,0,10,9},size.x,size.y,.1f);
        require(far.info.x>=4 && far.info.h>=18 && far.upgrade.w>=Text(1).measureTextWidth("UPGRADE 1140")+4 &&
                far.upgrade.w<actions.upgrade.w,"Even the smallest buttons fit the full upgrade price");
        require(bar.stock().x>=4 && bar.village(2).x+bar.village(2).w<=size.x-4 &&
                actions.info.y>bar.menu().y+bar.menu().h && actions.upgrade.x+actions.upgrade.w<size.x,
                "The dock and the actions of a building at the edge remain clickable");
        require(many.pages==2 && many.item(7).y+many.item(7).h<=many.arrow(0).y &&
                bar.menu().x+bar.menu().w<=size.x && bar.menu().y+bar.menu().h<many.y &&
                many.buy().y+many.buy().h<size.y,"Long building lists fit below the HUD in both orientations");
    }
}

static void checkTradeControls(SDL_Renderer* renderer, SDL_Surface* surface) {
    SceneManager scenes;
    TileScene scene(renderer,scenes,{});
    const auto hud=VillagePanel::layout(surface->w,surface->h);
    const auto click=[&](SDL_FRect box, bool touch=false) { clickVillage(scene,surface,box,touch); };
    const auto ready=[&] {
        scene.render(60);
        SDL_RenderPresent(renderer);
        const auto button=hud.upgrade();
        Uint8 r,g,b,a;
        return SDL_ReadSurfacePixel(surface,static_cast<int>(button.x+4),static_cast<int>(button.y+button.h-2),
                                    &r,&g,&b,&a) && r==255 && g==202 && b==99;
    };
    const auto wait=[&](int seconds) {
        for (int i=0;i<20*seconds;++i) scene.update(0.05);
    };
    click(hud.menu());
    click(hud.trade());
    click(hud.toggle(0),true);
    wait(60);
    require(!ready(),"A paused trade route cannot fund the market");
    click(hud.toggle(0));
    click(hud.route(0));
    wait(6);
    require(!ready(),"The travelling merchant must return before crediting grain");
    wait(35);
    require(ready(),"The first two loads unlock the market");
    click(hud.upgrade(),true);
    require(!ready(),"A single tap upgrades once and changes the next requirement");
    wait(80);
    require(ready(),"The second merchant funds the guild while the camera follows the first");
    click(hud.upgrade());
    wait(110);
    require(ready(),"The smith sends tools back with the third merchant");
    click(hud.upgrade());
    click(hud.menu());
    click(hud.build());
    const auto small=VillagePanel::layout(375,640);
    require(small.workshop().x+small.workshop().w<=small.build().x && small.build().y+small.build().h<=small.trade().y &&
            small.upgrade().y+small.upgrade().h<640 && small.toggle(0).x+small.toggle(0).w<=375,
            "The trade controls fit a narrow screen without obscuring construction");
}

static void checkControls(SDL_Renderer* renderer, SDL_Surface* surface, const char* path) {
    SceneManager scenes;
    TileScene scene(renderer,scenes,Selection{});
    const auto hud=VillagePanel::layout(surface->w,surface->h);
    const auto frame=[&](const char* name) {
        SDL_SetRenderDrawColor(renderer,19,27,40,255);
        SDL_RenderClear(renderer);
        scene.render(60);
        SDL_RenderPresent(renderer);
        if (!path) return;
        const std::string file=std::string(path).substr(0,std::string(path).find_last_of('.'))+"-"+name+".png";
        require(IMG_SavePNG(surface,file.c_str()),"Save the playable village preview");
    };
    const auto button=[&](SDL_EventType type,float x,float y) {
        SDL_Event event{};
        event.type=type;
        event.button.button=SDL_BUTTON_LEFT;
        event.button.down=type==SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.x=x;
        event.button.y=y;
        scene.handleEvent(event);
    };
    const auto click=[&](SDL_FRect box) {
        button(SDL_EVENT_MOUSE_BUTTON_DOWN,box.x+box.w/2,box.y+box.h/2);
        button(SDL_EVENT_MOUSE_BUTTON_UP,box.x+box.w/2,box.y+box.h/2);
    };
    // Count visible enemy target highlights without accessing scene internals.
    const auto pixels=[&](Uint8 red, Uint8 green, Uint8 blue, int left=0) {
        int count=0;
        for (int y=130;y<surface->h;++y) for (int x=left;x<surface->w;++x) {
            Uint8 r,g,b,a;
            if (SDL_ReadSurfacePixel(surface,x,y,&r,&g,&b,&a) && r==red && g==green && b==blue) {
                ++count;
            }
        }
        return count;
    };
    scene.update(1.0/60);
    frame("home");
    const auto arrows=commandMarkers(surface);
    require(arrows.size()==1,"Only the flower hero starts selected");
    const SDL_FPoint hero{arrows.front().x,arrows.front().y+30};
    button(SDL_EVENT_MOUSE_BUTTON_DOWN,260,150);
    SDL_Event drag{};
    drag.type=SDL_EVENT_MOUSE_MOTION;
    drag.motion.state=SDL_BUTTON_LMASK;
    drag.motion.x=850;
    drag.motion.y=715;
    scene.handleEvent(drag);
    frame("drag");
    button(SDL_EVENT_MOUSE_BUTTON_UP,850,715);
    frame("group");
    auto formation=commandMarkers(surface);
    const auto squad=formation.size();
    require(squad==1+VillageRoster::home.size(),"The drag rectangle selects all seven friendly units");
    SDL_SetModState(SDL_KMOD_SHIFT);
    click({hero.x,hero.y,0,0});
    SDL_SetModState(SDL_KMOD_NONE);
    frame("without-hero");
    require(commandMarkers(surface).size()==squad-1,"Shift-click removes just the hero");
    SDL_Event tap{};
    tap.tfinger.fingerID=1;
    tap.tfinger.x=hero.x/surface->w;
    tap.tfinger.y=hero.y/surface->h;
    tap.type=SDL_EVENT_FINGER_DOWN;
    scene.handleEvent(tap);
    tap.type=SDL_EVENT_FINGER_UP;
    scene.handleEvent(tap);
    frame("touch");
    require(commandMarkers(surface).size()==squad,"A touch adds the hero to the same selection");
    click(hud.menu());
    click(hud.workshop());
    frame("barracks");
    const UpgradeMenu team(surface->w,surface->h,7);
    click(team.item(1));
    click(team.close());
    click(hud.village(2));
    frame("golem");
    click(hud.village(1));
    frame("marshal");
    require(!scene.combatMusic(),"Viewing the Marshal without an attack stays peaceful");
    const int before=pixels(251,215,109);
    click({surface->w/2.0f,surface->h*0.48f-52,0,0});
    frame("target");
    require(scene.combatMusic(),"An attack order cues the battle arrangement");
    require(pixels(251,215,109)>before,"Clicking an enemy hall marks it as the group's target");
    for (int i=0;i<36;++i) scene.update(0.05);
    click(hud.village(0));
    frame("advance");
    // The route now depends on stair positions. Check the whole formation's
    // progress from its start instead of testing a fixed screen coordinate.
    auto advanced=commandMarkers(surface);
    require(advanced.size()==squad,"The entire group remains selected on the way to the village");
    const auto byX=[](SDL_FPoint a,SDL_FPoint b){return a.x<b.x;};
    std::sort(formation.begin(),formation.end(),byX);
    std::sort(advanced.begin(),advanced.end(),byX);
    for (size_t i=0;i<squad;++i)
        require(advanced[i].x>=formation[i].x+TILE_WIDTH,"Members of the group advance together on the village");
    SDL_Event escape{};
    escape.type=SDL_EVENT_KEY_DOWN;
    escape.key.scancode=SDL_SCANCODE_ESCAPE;
    scene.handleEvent(escape);
    frame("hero");
    require(commandMarkers(surface).size()==1,"Escape returns selection to the hero");
    click(hud.village(1));
    for (int i=0;i<164;++i) scene.update(0.05);
    frame("siege");
    for (int i=0;i<160;++i) scene.update(0.05);
    frame("battle");
    click(hud.menu());
    click(hud.workshop());
    frame("losses");
    const auto ready=[&](int i) {
        const auto card=team.item(i+1);
        Uint8 r,g,b,a;
        return SDL_ReadSurfacePixel(surface,static_cast<int>(card.x+card.w/2),static_cast<int>(card.y+card.h-2),
                                    &r,&g,&b,&a) && r==255 && g==202 && b==99;
    };
    int fallen=0;
    while (fallen<static_cast<int>(VillageRoster::home.size()) && !ready(fallen)) ++fallen;
    require(fallen<static_cast<int>(VillageRoster::home.size()),"Casualties unlock replacements in the barracks");
    click(team.item(fallen+1));
    click(team.buy());
    frame("replacement");
    const auto restored=team.item(fallen+1);
    Uint8 r,g,b,a;
    require(!ready(fallen) &&
            SDL_ReadSurfacePixel(surface,int(restored.x+80*team.s),int(restored.y+24*team.s),&r,&g,&b,&a) &&
            r==107 && g==227 && b==178,"The replacement returns with a full life bar");
}

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    auto* surface=SDL_CreateSurface(1104,855,SDL_PIXELFORMAT_RGBA32);
    require(surface!=nullptr,"Create roster surface");
    auto* renderer=SDL_CreateSoftwareRenderer(surface);
    require(renderer!=nullptr,"Create software renderer");
    checkBaseLayout();
    checkVillageEconomy();
    levelEconomyTests();
    checkVillageUpgrades();
    levelCombatTests(renderer);
    checkFlowerAttacks(renderer,surface,argc>1 ? argv[1] : nullptr);
    checkAllyAttacks();
    checkFriendlyInteractions(renderer,surface);
    checkAttackArt(renderer);
    checkVillageCombat(renderer);
    checkReplacements();
    checkArtwork(renderer);
    checkLevelArtwork(renderer);
    checkDayCycle(renderer,surface);
    checkFigureShadows(renderer,surface);
    checkBuildingShadows(renderer,surface);
    checkHealthBars(renderer);
    checkMineEntrance(renderer,surface);
    checkCartBends(renderer,surface);
    checkRailTraffic(renderer);
    checkMinecarts(renderer,surface);
    checkCameraPan(renderer,surface);
    checkBuilderControls(renderer,surface);
    checkConstruction(renderer,surface);
    checkUpgradeControls(renderer,surface);
    checkTradeControls(renderer,surface);
    checkControls(renderer,surface,argc>1 ? argv[1] : nullptr);
    if (argc>1) preview(renderer,argv[1]);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
}
