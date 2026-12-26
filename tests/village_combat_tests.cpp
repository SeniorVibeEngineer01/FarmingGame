#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "game/model/entities/player.h"
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/tile_model.h"
#include "game/model/village_builders.h"
#include "game/view/strategy_atlas.h"

namespace {
using C = StrategyCampaign;
using Battle = SkeletonEncounter;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"Village combat: %s\n",message);
        std::exit(1);
    }
}

void checkRaids(SDL_Renderer* renderer) {
    using End=Battle::Ending;
    const auto home=TileModel::tileToWorld(30,30);
    const SDL_FPoint wall{home.x+96,home.y};
    const SDL_FPoint post{home.x+164,home.y};
    TileModel land({},+[](int,int){return Biome::GRASS;});
    Player hero(renderer,&land);
    check(hero.setFootPosition({home.x-230,home.y}),"Move the hero clear of the siege");
    land.addStructureFootprint(home,35);
    land.addStructureFootprint(wall,18);
    Battle raid;
    raid.defend(home);
    raid.addWall(wall);
    raid.addFighter(post,C::Guard);
    raid.addBuilding({home.x+320,home.y},C::Hall,35,1);
    raid.addFighter({home.x+350,home.y},C::DarkMarshal);
    for (int i=0;i<359;++i) raid.update(.25,hero,land);
    check(!raid.raiders() && raid.approaching()==1,"The player gets a warning before departure");
    raid.update(.25,hero,land);
    check(raid.raiders()==1 && !raid.fighters()[2].raiding,"The first patrol leaves the Marshal at home");
    auto peace=raid;
    peace.addBuilding({home.x+430,home.y},C::Hall,35,2);
    peace.addFighter({home.x+450,home.y},C::Guard,TroopLook::Brummfels,2);
    peace.addBuilding(hero.getFootPosition(),C::Tower,25,1);
    peace.addFriendlyTower(post);
    peace.setTarget(0);
    peace.setTruces(1);
    check(!peace.hasTarget() && !peace.raiders() && peace.approaching()==2,
          "The Marshal withdraws his patrol but Brummfels is still hostile");
    peace.strike(0,100,land);
    peace.setTruces(2);
    for (int i=0;i<650;++i) peace.update(.25,hero,land);
    check(!peace.approaching() && !peace.raiders() && peace.health()==Battle::enemyMaxHealth &&
          peace.remainingPlayerHealth()==Battle::playerMaxHealth && !peace.threatened(hero.getFootPosition()),
          "A truce stops attacks and tower fire in both directions");
    peace.setTruces(0);
    check(peace.approaching()==2,"Replaying restores the next opponent");
    for (int i=0;i<150 && raid.wall(0).health;++i) {
        raid.update(.25,hero,land);
        check(raid.hall().health==10,"A blocking segment takes hits before the hall");
    }
    check(!raid.wall(0).health && land.canOccupy(wall),"Breaking a wall opens its collision footprint");
    std::ostringstream state;
    raid.writeBattle(state,hero,{});
    auto restored=raid;
    std::istringstream malformed("DEFENCE1 3 2 0 12");
    check(!restored.readBattle(malformed,hero,land,{}) && restored.hall().health==10,
          "Reject corrupt raids without partial state changes");
    std::istringstream saved(state.str());
    check(restored.readBattle(saved,hero,land,{}) && restored.raiders()==1 && !restored.wall(0).health,
          "The attack and breach survive a round trip");
    for (int i=0;i<150 && raid.ending()==End::None;++i) raid.update(.25,hero,land);
    check(raid.ending()==End::Escape,"A standing hero escapes a fallen hall");
    check(!raid.repair(C::Hall,0,land,hero.getFootPosition(),{}),"A lost village cannot be repaired");
    auto breach=restored;
    check(!breach.repair(C::Wall,0,land,hero.getFootPosition(),{}),"Do not entomb a raider in the breach");
    breach.strike(0,100,land);
    check(breach.repair(C::Wall,0,land,hero.getFootPosition(),{}) && breach.wall(0).health==1 && !land.canOccupy(wall),
          "A safe breach can be rebuilt with one hammer hit before the original cooldown");
    land.removeStructureFootprint(wall);
    restored.strike(0,100,land);
    restored.strike(1,100,land);
    for (int i=0;i<400;++i) restored.update(.25,hero,land);
    check(!restored.raiders() && !restored.approaching() && !land.canOccupy(wall) && restored.wall(0).health==10,
          "Ruins recover once safe and a destroyed rival hall cannot send another wave");
    land.removeStructureFootprint(wall);
    const SDL_FPoint corner{home.x+134.4f,home.y+38.4f};
    land.addStructureFootprint({home.x+96,home.y+48},30);
    check(land.crossesStructure(corner,{home.x+36,home.y+13}),
          "Even a subpixel clip of a workshop corner blocks a long path");
    Battle flank;
    flank.defend(home);
    flank.addBuilding({home.x+320,home.y},C::Hall,35,1);
    flank.addFighter(corner,C::Guard);
    for (int i=0;i<560 && flank.ending()==End::None;++i) flank.update(.25,hero,land);
    check(flank.ending()==End::Escape,"A lone guard rounds the workshop to reach the hall");
    Battle pair;
    pair.defend(home);
    std::ostringstream rush;
    rush<<"DEFENCE1 1 50 2 0 0 25 "<<home.x-230<<' '<<home.y<<'\n';
    for (float dx:{-58.f,58.f}) {
        pair.addFighter({home.x+dx,home.y},C::Guard);
        rush<<"5 "<<home.x+dx<<' '<<home.y<<" 1\n";
    }
    std::istringstream simultaneous(rush.str());
    check(pair.readBattle(simultaneous,hero,land,{}),"Load two raiders at the hall");
    pair.update(.01,hero,land);
    check(pair.lethalHallHitIn(5)>0,"Two simultaneous blows can be lethal together");
    pair.strike(0,100,land);
    check(!pair.lethalHallHitIn(5),"One surviving guard cannot take the last two hit points");

    for (int base : {1,2}) {
        Battle attack;
        attack.defend(home);
        const SDL_FPoint foe{home.x+58,home.y};
        attack.addFighter(foe,C::Guard,base==2?TroopLook::Brummfels:TroopLook::Standard,base);
        std::ostringstream record;
        record<<"DEFENCE1 1 50 1 0 0 25 "<<home.x-230<<' '<<home.y<<"\n5 "<<foe.x<<' '<<foe.y<<" 1\n";
        std::istringstream snapshot(record.str());
        check(attack.readBattle(snapshot,hero,land,{}),"Load a fallen hero during a siege");
        for (int i=0;i<40 && !attack.lethalHallHitIn(.46f);++i) attack.update(.1,hero,land);
        check(attack.lethalHallHitIn(.46f)>0 && attack.hall().health==1 && attack.ending()==End::None,
              "Identify the committed lethal blow before damage, including the golem stomp");
        auto savedHall=attack;
        savedHall.strike(0,100,land);
        check(!savedHall.lethalHallHitIn(.46f),"Defeating the attacker cancels the camera cue");
        if (base==1) {
            savedHall=attack;
            check(savedHall.repair(C::Hall,0,land,hero.getFootPosition(),{}) && !savedHall.lethalHallHitIn(.46f),
                  "Repairing above lethal damage cancels the camera cue");
        }
        for (int i=0;i<40;++i) attack.update(.25,hero,land);
        check(attack.ending()==(base==2?End::Awakening:End::Pardon) && attack.downTime()>0,
              "The winning force determines the fallen hero's ending");
    }
}

void checkWoodland() {
    const auto biome=+[](int x,int) {
        return x<48 ? Biome::SHALLOW_WATER : x<80 ? Biome::FOREST : Biome::SNOW;
    };
    TileModel land({},biome), again({},biome);
    std::array<bool,12> seen{};
    bool grove=false;
    for (int y=48;y<88;++y) for (int x=40;x<120;++x) {
        const int id=y*TILE_SIZE+x;
        const auto tree=land.tree(id);
        const auto copy=again.tree(id);
        check(bool(tree)==bool(copy),"The same region always produces the same woodland");
        if (!tree) continue;
        check(x>=48 && !land.stairsAt(x,y) && !land.isWaterAt(tree->foot),
              "Trunks stay clear of water and stairs");
        check(tree->art>=0 && tree->art<12 && (tree->art>=6)==(x>=80) &&
              tree->art==copy->art && tree->foot.x==copy->foot.x && tree->foot.y==copy->foot.y,
              "Tree art and root offsets are stable, with winter art in snow");
        seen[tree->art]=true;
        if (x<79 && land.tree(id+1) && land.tree(id+TILE_SIZE) && land.tree(id+TILE_SIZE+1))
            grove=true;
    }
    check(grove && std::all_of(seen.begin(),seen.end(),[](bool found){return found;}),
          "Forests include contiguous stands and all six summer and winter variants");
    const auto tree=land.treeIn(TileModel::tileToWorld(64,64),160,160);
    check(tree && !land.chop(tree->id) && land.tree(tree->id),"An initial blow leaves the tree standing");
    std::stringstream save;
    land.writeTrees(save);
    VillageSupplies supplies;
    Battle battle;
    std::vector<Battle::Defender> allies;
    VillageUpgrades levels{supplies,battle,allies};
    VillageBuilder logger(5,tree->foot,false);
    logger.motion=VillageBuilder::Chopping;
    logger.treeId=tree->id;
    const auto trunk=logger.lampTarget(levels,land);
    check(trunk && trunk->x==tree->foot.x && trunk->y==tree->foot.y,"The axe lamp targets the tree trunk");
    check(again.readTrees(save) && !again.chop(tree->id) && again.chop(tree->id) &&
          !again.chop(tree->id) && !again.treeIn(tree->foot,1,1),
          "Partial hits resume and only the third hit yields wood");
    check(!logger.lampTarget(levels,again),"A tree felled by another builder stops catching light");
    std::istringstream bad("WOODLAND1 2 17 1 17 2");
    check(!again.readTrees(bad) && again.felled(tree->id),"Duplicate tree records cannot overwrite progress");
}

void checkBuilders(SDL_Renderer* renderer) {
    const auto hall=TileModel::tileToWorld(30,30);
    const SDL_FPoint tower{hall.x+128,hall.y},hut{hall.x-164,hall.y};
    TileModel land({},+[](int,int){return Biome::GRASS;});
    for (const auto& building : std::array<IsoBases::Placement,3>{{
            {C::Hall,hall,false},{C::Tower,tower,false},{C::BuilderHut,hut,false}}})
        land.addStructureFootprint(building.foot,building.buildingHalfWidth());
    Player hero(renderer,&land);
    Battle raid;
    raid.defend(hall);
    raid.addFriendlyTower(tower);
    std::ostringstream data;
    data<<"DEFENCE1 1 50 9 0 5 0 "<<hall.x-230<<' '<<hall.y<<"\n";
    for (int dy : {-6,6,0}) {
        const SDL_FPoint p{tower.x+46,tower.y+dy};
        raid.addFighter(p,C::Guard);
        raid.setFighterLevel(raid.fighters().size()-1,3);
        data<<"9 "<<p.x<<' '<<p.y<<" 1\n";
    }
    std::istringstream loaded(data.str());
    check(raid.readBattle(loaded,hero,land,{}) && raid.friendlyTower(0).health==8,
          "Pre-tower saves load with fully operational defences");
    auto restored=raid;
    raid.update(.05,hero,land);
    check(std::count_if(raid.fighters().begin(),raid.fighters().end(),[](const auto& f){
        return f.siegeTarget==-2;
    })==2,"Only two raiders split off to clear a tower on the approach");
    for (int i=0;i<100 && raid.friendlyTower(0).health;++i) raid.update(.1,hero,land);
    check(raid.friendlyTower(0).health==0 && !raid.friendlyTower(0).shotTime && land.canOccupy(tower),
          "Raider attacks silence the tower, cancel projectiles and open the foundation");
    std::ostringstream save;
    raid.writeBattle(save,hero,{});
    land.addStructureFootprint(tower,25);
    std::istringstream bad("DEFENCE2 1 50 9 0 5 0 0 960 1 9\n");
    check(!restored.readBattle(bad,hero,land,{}) && restored.friendlyTower(0).health==8,
          "Excess tower health cannot overwrite the battle");
    std::istringstream resume(save.str());
    check(restored.readBattle(resume,hero,land,{}) && !restored.friendlyTower(0).health && land.canOccupy(tower),
          "A destroyed tower stays out of service across reloads");
    for (int i=0;i<5;++i) restored.update(.1,hero,land);
    check(!restored.friendlyTower(0).shotTime && !restored.repair(C::Tower,0,land,hero.getFootPosition(),{}),
          "A ruin cannot fire, and reconstruction waits for the raiders to leave");
    for (int i=0;i<3;++i) restored.strike(i,100,land);

    VillageSupplies supplies;
    std::vector<Battle::Defender> allies;
    VillageUpgrades levels{supplies,restored,allies};
    levels.addSite({C::BuilderHut,hut,false});
    VillageBuilder builder(5,hut,false),other(5,hut,true);
    check(!builder.assign(1,levels,land) && !builder.assign(27,levels,land) &&
          builder.assign(3,levels,land) && other.assign(0,levels,land),
          "Each builder can take an independent job, only at damaged defences");
    auto tick=[&](VillageBuilder& worker) {
        worker.update(.1f,levels,restored,land,hero.getFootPosition(),allies);
        check(land.canOccupy(worker.position),"Builders walk around the hall and stay outside restored foundations");
    };
    auto manual=builder;
    check(!manual.moveTo(hall,land) && manual.target==3,
          "An invalid ground order leaves the current repair intact");
    for (int i=0;i<120 && manual.motion!=VillageBuilder::Hammering;++i) tick(manual);
    const auto repairLight=manual.lampTarget(levels,land);
    check(repairLight && repairLight->x==tower.x && repairLight->y==tower.y,
          "The light points at the damaged tower during repairs");
    const SDL_FPoint rally{hall.x+128,hall.y+145},block{rally.x,hall.y+82};
    check(manual.motion==VillageBuilder::Hammering && manual.moveTo(rally,land) && manual.target==-1,
          "A ground order interrupts an active repair");
    const auto pathLight=manual.lampTarget(levels,land);
    check(pathLight && pathLight->y>manual.position.y &&
          std::abs(std::hypot(pathLight->x-manual.position.x,pathLight->y-manual.position.y)-48)<.01f,
          "A movement order redirects the lamp a short distance ahead");
    land.addStructureFootprint(block,25);
    for (int i=0;i<90;++i) tick(manual);
    land.removeStructureFootprint(block);
    check(manual.motion==VillageBuilder::Idle && manual.position.x==rally.x && manual.position.y==rally.y &&
          !restored.friendlyTower(0).health,"A new obstacle reroutes the builder to the order, not back to the hut");
    check(!manual.lampTarget(levels,land),"No light target remains after arrival");
    std::ostringstream parked;
    manual.write(parked);
    std::istringstream atRest(parked.str()),old("128 1105 -1 0"),badGoal("128 1105 -1 0 999999 0");
    VillageBuilder loadedWorker(5,hut,false);
    check(!loadedWorker.read(badGoal,levels,land) && loadedWorker.read(atRest,levels,land),
          "Saved ground orders must be inside the map");
    tick(loadedWorker);
    check(loadedWorker.motion==VillageBuilder::Idle && loadedWorker.position.x==rally.x &&
          loadedWorker.position.y==rally.y && loadedWorker.assign(3,levels,land),
          "A parked builder stays put across a reload and can take a fresh repair");
    check(loadedWorker.read(old,levels,land,false,1) && loadedWorker.motion==VillageBuilder::Walking,
          "Builders from older saves without an explicit order still return home");
    std::istringstream prior("128 1105 -1 0 128 1105");
    check(loadedWorker.read(prior,levels,land,false,2) && loadedWorker.treeId==-1,
          "A saved ground order from before forestry has no tree target");
    for (int i=0;i<18;++i) tick(builder);
    std::ostringstream enRoute;
    builder.write(enRoute);
    VillageBuilder resumed(5,hut,false);
    std::istringstream saved(enRoute.str()),corrupt("0 900 999 0");
    check(!resumed.read(corrupt,levels,land) && resumed.read(saved,levels,land) && resumed.target==3 &&
          std::abs(resumed.position.x-builder.position.x)<.01f,"An interrupted walk resumes with the same target");
    bool hammered=false;
    for (int i=0;i<310;++i) {
        tick(resumed);
        tick(other);
        hammered|=resumed.motion==VillageBuilder::Hammering;
    }
    check(hammered && restored.hall().health==10 && restored.friendlyTower(0).health==8 && !land.canOccupy(tower) &&
          resumed.target==-1 && resumed.motion==VillageBuilder::Idle && resumed.position.x==resumed.home.x &&
          other.motion==VillageBuilder::Idle && !resumed.assign(3,levels,land),
          "The crew repairs the hall and tower to capacity, then returns home");
    // A diagonal run leaves just a narrow strip clear on each side.
    const SDL_FPoint wall{hall.x-64,hall.y-96};
    for (int i : {0,-1,1}) {
        const SDL_FPoint p{wall.x+32*i,wall.y+16*i};
        levels.addSite({C::Wall,p,false});
        land.addStructureFootprint(p,18);
    }
    std::ostringstream wallData;
    wallData<<"DEFENCE1 1 50 10 0 5 0 "<<hall.x-230<<' '<<hall.y<<"\n7 0\n10 0\n10 0\n";
    for (const auto& foe : restored.fighters())
        wallData<<0<<' '<<foe.position.x<<' '<<foe.position.y<<" 0\n";
    std::istringstream missingStones(wallData.str());
    check(restored.readBattle(missingStones,hero,land,{}) && other.assign(6,levels,land),
          "A damaged segment remains accessible in a tight diagonal row");
    for (int i=0;i<180;++i) tick(other);
    check(restored.wall(0).health==10 && other.motion==VillageBuilder::Idle,
          "The builder repairs a wall without clipping neighbouring foundations");
    restored.addFighter({tower.x+50,tower.y},C::Guard);
    restored.update(.1,hero,land);
    check(restored.friendlyTower(0).shotTime>0,"A repaired tower resumes firing");
}

void checkTowers(SDL_Renderer* renderer, TileModel& arena, Player& hero, SDL_FPoint home) {
    Battle attack;
    check(hero.setFootPosition({home.x+230,home.y}),"Move the hero outside tower range");
    attack.addBuilding(home,C::Tower,25,1);
    attack.addBuilding({home.x-90,home.y},C::Tower,25,2);
    attack.addFighter({home.x-45,home.y},C::Shield,TroopLook::Standard,2);
    std::array allies{Battle::Defender{{home.x+140,home.y},4,4}};
    for (int i=0;i<20;++i) attack.update(0.05,hero,arena,allies);
    check(allies[0].health==4 && attack.fighters()[2].health==5,"No long-range or inter-village damage");

    allies[0].position.x = home.x+100;
    attack.update(0.05,hero,arena,allies);
    attack.update(0.15,hero,arena,allies);
    check(attack.fighters()[0].shotTime>0 && attack.fighters()[1].shotTime==0 && allies[0].health==4,
          "Only the nearby tower shoots, with damage delayed until impact");
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    attack.renderTowerShots(renderer,arena,1,80-home.x,160-home.y);
    const SDL_Rect sample{80,0,100,170};
    SDL_Surface* image=SDL_RenderReadPixels(renderer,&sample);
    check(image!=nullptr,"Capture the tower projectile");
    int visible=0;
    for (int y=0;y<image->h;++y) for (int x=0;x<image->w;++x) {
        Uint8 r,g,b,a;
        if (SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a) && r==255 && g==126 && b==69) ++visible;
    }
    SDL_DestroySurface(image);
    check(visible>0,"A tower projectile is visible between launch and impact");
    attack.update(0.2,hero,arena,allies);
    check(allies[0].health==3,"A tower deals one hit on impact");
    for (int i=0;i<10 && attack.fighters()[0].shotTime==0;++i) attack.update(0.1,hero,arena,allies);
    check(attack.fighters()[0].shotTime>0,"A surviving tower reloads");
    allies[0].position.x = home.x+140;
    for (int i=0;i<4;++i) attack.update(0.1,hero,arena,allies);
    check(allies[0].health==3 && attack.fighters()[0].shotTarget.x==home.x+100,
          "A tower shot ends at its last in-range aim when the target escapes");
    allies[0].position.x = home.x+100;
    attack.strike(0,8,arena);
    attack.revive(0);
    for (int i=0;i<20;++i) attack.update(0.1,hero,arena,allies);
    check(!attack.health() && allies[0].health==3,"Destroyed towers stop attacking and cannot be recruited");

    Battle defense;
    defense.addFriendlyTower(home);
    defense.addFighter({home.x+60,home.y},C::Guard,TroopLook::Standard,1);
    defense.addFriendlyTower({home.x-260,home.y});
    defense.addFighter({home.x-220,home.y},C::Guard,TroopLook::Standard,2);
    for (int i=0;i<6;++i) defense.update(0.1,hero,arena);
    check(defense.health()==4 && defense.fighters()[1].health==4,
          "The original and a newly built tower independently defend their own surroundings");
    defense.strike(0,4,arena);
    defense.revive(0);
    const auto& guard = defense.fighters()[0];
    check(guard.health==5 && guard.base==1 && guard.look==TroopLook::Standard && guard.position.x==home.x+60,
          "An enemy recruit retains its base, post and drawing");
}

void checkStomp(TileModel& arena, Player& hero, SDL_FPoint home) {
    for (float endX : {25.0f,75.0f,-25.0f}) {
        Battle battle;
        battle.addFighter(home,C::Guard,TroopLook::Brummfels,2);
        check(hero.setFootPosition({home.x+25,home.y}),"Place the hero within stomp range");
        std::array allies{Battle::Defender{{home.x+28,home.y},4,4}};
        battle.update(0.05,hero,arena,allies);
        const auto& boss=battle.fighters()[0];
        check(boss.attackVariant==0 && boss.windup>0 && boss.health>Battle::enemyMaxHealth,"Boss prepares a stomp");
        check(boss.windup>1.6f && Battle::stompDuration>4.8f,"The stomp keeps the full heavy lift and recovery");
        for (int i=0;i<40 && boss.windup>0.05f;++i) battle.update(0.05,hero,arena,allies);
        check(battle.remainingPlayerHealth()==5 && boss.windup>0,"No damage before sole contact");
        check(hero.setFootPosition({home.x+endX,home.y}),"Stay, retreat or dodge behind the raised foot");
        battle.update(0.10,hero,arena,allies);
        const int expected=endX==25?3:5;
        const auto frame=RosterSprites::brummfels.clips[5].frame(1-boss.strikeAnimation/Battle::stompDuration);
        check(battle.remainingPlayerHealth()==expected && frame==24,"Recheck range and side at sole contact");
        for (int i=0;i<62;++i) battle.update(0.05,hero,arena,allies);
        check(boss.strikeAnimation>0 && battle.remainingPlayerHealth()==expected && allies[0].health==4 && boss.shotTime==0 && boss.position.x==home.x,
              "Brummfels completes recovery without retargeting, chasing or dealing follow-up damage");
    }
    Battle heavy;
    heavy.addFighter(home,C::Guard,TroopLook::Brummfels,2);
    check(hero.setFootPosition({home.x+90,home.y}),"Place hero beyond stomp range");
    for (int i=0;i<10;++i) heavy.update(0.1,hero,arena);
    check(std::abs(heavy.getPosition().x-home.x-16)<0.01f,"Heavy gait covers exactly one stride per second");
}

void checkEnemyAttacks(SDL_Renderer* renderer, TileModel& arena, Player& hero, SDL_FPoint home) {
    check(hero.setFootPosition({home.x+230,home.y}),"Move the hero outside the encounter");
    StrategySprites::Atlas atlas(renderer);
    const auto test = [&](VillageRoster::Unit unit) {
        if (unit.look==TroopLook::Brummfels) return;
        const bool vines=unit.kind==C::DarkMarshal;
        const bool ranged=unit.kind==C::Archer || C::flying(unit.kind);
        const float reach=vines?82.0f:unit.kind==C::Archer?92.0f:ranged?76.0f:Battle::strikeRange;
        Battle battle;
        battle.addFighter(home,unit.kind,unit.look);
        const auto& enemy=battle.fighters().front();
        std::array allies{Battle::Defender{{home.x+reach+1,home.y},8,8}};
        battle.update(0,hero,arena,allies);
        check(enemy.windup==0,"No windup outside the unit's own attack range");
        for (int variant=0;variant<(vines?5:3);++variant) {
            allies[0].position.x=home.x+reach;
            for (int i=0;i<40 && enemy.windup==0;++i) battle.update(0.05,hero,arena,allies);
            check(enemy.windup>0 && enemy.attackVariant==variant && enemy.shotTarget.x==home.x+reach,
                  "Each attack variant starts on the selected target at maximum range");
            const float length=Battle::attackDuration(unit.kind,variant,true);
            check(length>=0.95f && enemy.windup==length*0.5f,"The full clip sets the enemy's windup");
            allies[0].position.x-=5;
            for (int i=0;i<40 && enemy.windup>0.05f;++i) battle.update(0.05,hero,arena,allies);
            check(enemy.windup>0 && allies[0].health==8-variant,"No damage before contact");
            battle.update(0.05,hero,arena,allies);
            const float aim=home.x+reach-(vines?0:5);
            check(enemy.strikeAnimation==length*0.5f && enemy.shotTime==0 && enemy.shotTarget.x==aim
                  && allies[0].health==7-variant,"One hit on the aimed target, with vines fixed to the original ground");
            if (ranged) {
                SDL_SetRenderDrawColor(renderer,0,0,0,255);
                SDL_RenderClear(renderer);
                const float y=home.y-arena.getElevationAtWorld(aim,home.y)-22;
                battle.renderEnemy(enemy,renderer,arena,atlas,1,240-aim,180-y);
                const SDL_Rect sample{237,177,7,7};
                SDL_Surface* image=SDL_RenderReadPixels(renderer,&sample);
                check(image!=nullptr,"Read the ranged hit frame");
                bool visible=false;
                for (int row=0;row<image->h;++row) for (int col=0;col<image->w;++col) {
                    Uint8 r,g,b,a;
                    if (SDL_ReadSurfacePixel(image,col,row,&r,&g,&b,&a) && r && g && b) visible=true;
                }
                SDL_DestroySurface(image);
                check(visible,"The ranged strike reaches the defender's torso on the damage frame");
            }
            allies[0].position.x=home.x-115;
            battle.update(0.1,hero,arena,allies);
            check(enemy.position.x==home.x && !enemy.walking && enemy.heading.x>0 && enemy.shotTarget.x==aim,
                  "The attacker finishes the strike without sliding, turning or redirecting it");
        }
    };
    for (const auto& unit : VillageRoster::marshal) test(unit);
    for (const auto& unit : VillageRoster::golem) test(unit);
}
}

void checkVillageCombat(SDL_Renderer* renderer) {
    TileModel arena(Selection{},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(20,20);
    Player hero(renderer,&arena);
    checkWoodland();
    checkRaids(renderer);
    checkBuilders(renderer);
    checkTowers(renderer,arena,hero,home);
    checkStomp(arena,hero,home);
    checkEnemyAttacks(renderer,arena,hero,home);

    TileModel channel(Selection{},+[](int x,int){return x==20 ? Biome::SHALLOW_WATER : Biome::GRASS;});
    Player across(renderer,&channel);
    check(across.setFootPosition(TileModel::tileToWorld(21,20)),"Start across a river");
    Battle sky;
    const auto bank=TileModel::tileToWorld(19,20);
    sky.addFighter(bank,C::Bee,TroopLook::Standard,1);
    for (int i=0;i<20;++i) sky.update(0.05,across,channel);
    check(sky.remainingPlayerHealth()==4 && sky.getPosition().x==bank.x,"Flying enemies can attack across water");

    Battle siege;
    const auto distant=TileModel::tileToWorld(34,20);
    arena.addStructureFootprint(distant,35);
    arena.addStructureFootprint(TileModel::tileToWorld(22,20),35);
    siege.addBuilding(distant,C::Hall,35,2);
    const auto step=siege.approach(0,home,arena,true);
    check((step.x!=home.x || step.y!=home.y) && arena.canOccupy(step),
          "A blocked approach continues towards a hall beyond the local pathfinding window");
}
