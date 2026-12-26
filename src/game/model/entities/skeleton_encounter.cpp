#include "skeleton_encounter.h"

#include <cmath>
#include <utility>
#include <queue>
#include <limits>
#include "game/model/building_levels.h"
#include "game/model/entities/player.h"
#include "game/model/tile_model.h"
#include "game/view/strategy_atlas.h"

float SkeletonEncounter::attackDuration(StrategyCampaign::Kind kind, int variant, bool enemy) {
    using C = StrategyCampaign;
    using namespace RosterSprites;
    // Directions share timings. In every standard sheet the five gestures precede the attacks.
    const int clip=5+variant;
    if (kind==C::Bee) return bee.clips.at(clip).duration()/1000.0f;
    if (kind==C::Dragonfly) return dragonfly.clips.at(clip).duration()/1000.0f;
    if (kind==C::DarkMarshal && variant>=3) return eclipse.clips.at(variant-3).duration()/1000.0f;
    if (kind<C::Worker || kind>C::DarkMarshal) return C::attackDuration(kind);
    static constexpr std::array sheets{&worker,&blade,&shield,&spark,&guard,&archer,&marshal};
    const auto& sheet=enemy && kind==C::Worker ? enemy_worker : *sheets.at(kind-C::Worker);
    return sheet.clips.at(clip).duration()/1000.0f;
}

float SkeletonEncounter::attackPhase(const Fighter& enemy) {
    const float duration=enemy.isGolem() ? stompDuration : attackDuration(enemy.kind,enemy.attackVariant,true);
    // The atlas maps each ordinary attack's contact frame to phase 0.5.
    if (enemy.windup>0) return (enemy.isGolem() ? stompContact : 0.5f)-enemy.windup/duration;
    return 1.0f-enemy.strikeAnimation/duration;
}

bool SkeletonEncounter::spawn(TileModel& terrain, SDL_FPoint start, StrategyCampaign::Kind kind) {
    playerSpawn = start;
    const auto center = TileModel::worldToTile(start.x, start.y);
    const int sx = static_cast<int>(std::round(center.x)), sy = static_cast<int>(std::round(center.y));
    for (int radius = 2; radius <= 5; ++radius) {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = radius; dx >= -radius; --dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
                const auto point = TileModel::tileToWorld(sx + dx, sy + dy);
                const float gap = distance(start, point);
                // Keep the post near the edge of initial sight, outside immediate melee range.
                const bool marshal = kind == StrategyCampaign::DarkMarshal;
                if (gap < (marshal ? 137.0f : 85.0f) || (marshal && gap > 155.0f)
                    || !clearPath(terrain, start, point)) continue;
                addFighter(point, kind);
                return true;
            }
        }
    }
    return false;
}

void SkeletonEncounter::select(float x, float y, TileModel& terrain, const StrategySprites::Atlas* atlas) {
    setTarget(targetAt(x, y, terrain, atlas));
}

std::optional<std::size_t> SkeletonEncounter::targetAt(float x, float y, TileModel& terrain,
                                                       const StrategySprites::Atlas* atlas, bool preferTower) const {
    std::optional<std::size_t> hit;
    float best = std::numeric_limits<float>::infinity();
    bool towerHit=false;
    const SDL_FPoint click{x,y};
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        const auto& enemy = enemies[i];
        if (enemy.health <= 0 || allied(enemy.base)) continue;
        const auto p = enemy.position;
        const float base = p.y - terrain.getElevationAtWorld(p.x,p.y);
        auto box = atlas ? atlas->spriteBounds(enemy.kind, true, {p.x,base}, 2.0f,enemy.look)
                         : SDL_FRect{p.x-24,base-56,48,60};
        if (!enemy.isBuilding()) {
            box.x -= 3;
            box.w += 6;
            box.h += 6;
        }
        if (!SDL_PointInRectFloat(&click,&box)) continue;
        const float gap = distance(click,{p.x,base-box.h*0.4f});
        // An explicit attack order can pick a tower even with a guard in front of it.
        const bool tower=preferTower && enemy.kind==StrategyCampaign::Tower;
        if ((tower && !towerHit) || (tower==towerHit && gap<best)) {
            best=gap;
            hit=i;
            towerHit=tower;
        }
    }
    return hit;
}

bool SkeletonEncounter::canStrike(std::size_t index, SDL_FPoint foot, TileModel& terrain,
                                  float reach, bool allowWater) const {
    return index < enemies.size() && !allied(enemies[index].base) && inReach(terrain,foot,enemies[index],reach,allowWater);
}

SDL_FPoint SkeletonEncounter::approach(std::size_t index, SDL_FPoint foot, TileModel& terrain, bool allowWater) const {
    if (index >= enemies.size() || enemies[index].health <= 0) return foot;
    const auto& enemy = enemies[index];
    const auto edge = attackPoint(enemy,foot);
    if (clearPath(terrain,foot,edge,allowWater)) return edge;
    return nextDryWaypoint(terrain,foot,enemy.position,enemy.isBuilding() ? &enemy : nullptr,allowWater);
}

void SkeletonEncounter::strike(std::size_t index, int damage, TileModel& terrain) {
    if (index >= enemies.size() || enemies[index].health <= 0) return;
    auto& enemy = enemies[index];
    if (allied(enemy.base)) return;
    enemy.health = std::max(0,enemy.health-damage);
    enemy.hitFlash = 0.2f;
    if (enemy.health != 0) return;
    if (target == index) target.reset();
    for (auto& tower : friendlyTowers)
        if (tower.victim == index) tower.victim.reset();
    if (enemy.isBuilding()) terrain.removeStructureFootprint(enemy.position);
}

// Preserve existing wounds. A fallen post can only be filled by recruitment.
int SkeletonEncounter::changeLevel(int& level, int& health, int next, int maximum) {
    if (next<1 || next>maximum) return 0;
    const int delta = healthBonus(next)-healthBonus(level);
    if (health>0) health = std::max(1,health+delta);
    level = next;
    return delta;
}

void SkeletonEncounter::setFighterLevel(std::size_t index, int next) {
    if (index>=enemies.size()) return;
    auto& fighter = enemies[index];
    changeLevel(fighter.level,fighter.health,next,fighter.isBuilding()?BuildingLevels::maximum:3);
}

void SkeletonEncounter::setFriendlyTowerLevel(std::size_t index, int next) {
    if (index>=friendlyTowers.size()) return;
    auto& tower = friendlyTowers[index];
    changeLevel(tower.level,tower.health,next,BuildingLevels::maximum);
}

void SkeletonEncounter::returnToPost(Fighter& fighter) {
    const auto look = fighter.look;
    const int base = fighter.base;
    const int level = fighter.level;
    fighter = {fighter.home,fighter.home,fighter.kind};
    fighter.look = look;
    fighter.base = base;
    fighter.level = level;
    fighter.health = fighter.maxHealth();
}

void SkeletonEncounter::revive(std::size_t fighterIndex) {
    if (fighterIndex >= enemies.size()) return;
    auto& fighter = enemies[fighterIndex];
    if (fighter.health <= 0 && !fighter.isBuilding() && !fighter.isGolem()
        && fighter.kind != StrategyCampaign::DarkMarshal) returnToPost(fighter);
}

SDL_FPoint SkeletonEncounter::movementWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint goal, bool allowWater) {
    if (clearPath(terrain,from,goal,allowWater)) return goal;
    return nextDryWaypoint(terrain,from,goal,nullptr,allowWater);
}

void SkeletonEncounter::assist(Player& player, TileModel* terrain) const {
    if (!target || player.isJumping() || attackTime>0) return;
    const auto foot = player.getFootPosition();
    const auto edge = attackPoint(enemies[*target],foot);
    if (terrain ? !player.isSwimming() && canStrike(*target,foot,*terrain) : distance(foot,edge) <= strikeRange) return;
    player.moveToward(terrain ? approach(*target,foot,*terrain,true) : edge, 0.0);
}

std::optional<std::size_t> SkeletonEncounter::chooseVictim(const Fighter& enemy, SDL_FPoint hero,
                                                           bool heroAvailable, std::span<const Defender> allies) {
    const auto available = [&](std::size_t index) {
        if (index == 0) return heroAvailable ||
            ((enemy.kind == StrategyCampaign::DarkMarshal || enemy.isGolem()) && enemy.windup > 0 && enemy.victim == 0);
        return index <= allies.size() && allies[index - 1].health > 0;
    };
    const auto position = [&](std::size_t index) { return index == 0 ? hero : allies[index - 1].position; };
    // A winding-up blow stays committed to one target. Moving away can make it miss.
    if (enemy.windup > 0 || enemy.strikeAnimation > 0) {
        if (enemy.victim && available(*enemy.victim)) return enemy.victim;
        return std::nullopt;
    }
    if (enemy.retreating) return std::nullopt;
    if (enemy.kind == StrategyCampaign::DarkMarshal && heroAvailable
        && distance(enemy.position,hero) < detectionRange(enemy.kind) && distance(enemy.home,hero) <= 175.0f)
        return 0;
    std::optional<std::size_t> closest;
    float nearest = detectionRange(enemy.kind);
    for (std::size_t i = 0; i <= allies.size(); ++i) {
        if (!available(i)) continue;
        const auto point = position(i);
        const float gap = distance(enemy.position,point);
        if (gap >= nearest || (!enemy.raiding && distance(enemy.home,point) > 175.0f)) continue;
        closest = i;
        nearest = gap;
    }
    return closest;
}

bool SkeletonEncounter::updateTower(Fighter& tower, float elapsed, SDL_FPoint hero, bool heroAvailable,
                                    std::span<const Defender> allies) {
    // A home tower selects enemy indices. Hostile towers use 0 for the hero, then 1-based ally slots.
    const bool friendly = tower.base == 0;
    const auto available = [&](std::size_t index) {
        if (friendly) return index < enemies.size() && !allied(enemies[index].base) &&
            enemies[index].health > 0 && !enemies[index].isBuilding();
        return index == 0 ? heroAvailable : index <= allies.size() && allies[index-1].health > 0;
    };
    const auto position = [&](std::size_t index) {
        if (friendly) return enemies[index].position;
        return index == 0 ? hero : allies[index-1].position;
    };
    tower.cooldown = std::max(0.0f,tower.cooldown-elapsed);
    if (tower.shotTime > 0) {
        tower.shotTime = std::max(0.0f,tower.shotTime-elapsed);
        if (!tower.victim || !available(*tower.victim)) {
            tower.victim.reset();
            return false;
        }
        const auto aim = position(*tower.victim);
        if (distance(tower.position,aim) > towerRange) return false;
        tower.shotTarget = aim;
        return tower.shotTime == 0;
    }
    if (tower.cooldown > 0) return false;
    tower.victim.reset();
    float reach = towerRange;
    const std::size_t count = friendly ? enemies.size() : allies.size()+1;
    for (std::size_t i=0; i<count; ++i) {
        if (!available(i)) continue;
        const auto candidate = position(i);
        const float gap = distance(tower.position,candidate);
        if (gap > reach) continue;
        reach = gap;
        tower.victim = i;
        tower.shotTarget = candidate;
    }
    if (tower.victim) {
        tower.shotTime = towerFlight;
        tower.cooldown = BuildingLevels::cooldownMs(tower.level)/1000.f;
    }
    return false;
}

void SkeletonEncounter::update(double dt, Player& player, TileModel& terrain, std::span<Defender> allies) {
    const float elapsed = static_cast<float>(std::clamp(dt, 0.0, 0.25));
    if (outcome!=Ending::None) return;
    updateDefence(elapsed,terrain,player,allies);
    const auto foot = player.getFootPosition();
    const bool grounded = playerHealth>0 && !player.isSwimming() && !player.isJumping() && dry(terrain, foot);
    attackTime = std::max(0.0f, attackTime - elapsed);
    playerHitCooldown = std::max(0.0f, playerHitCooldown - elapsed);
    for (auto& ally : allies) ally.hitCooldown = std::max(0.0f,ally.hitCooldown-elapsed);
    if (!grounded) pendingStrike.reset();
    if (contactAt>=0) updateStrike(terrain,foot,grounded);
    const bool autoAttack = target && inReach(terrain,foot,enemies[*target],strikeRange);
    if (grounded && attackTime == 0.0f && (pendingStrike || autoAttack)) performStrike(terrain,player,foot);
    // Give raiders the same protection from overlapping tower volleys as the home squad.
    for (auto& foe : enemies) foe.towerHitCooldown=std::max(0.f,foe.towerHitCooldown-elapsed);
    for (auto& tower : friendlyTowers) {
        tower.hitFlash=std::max(0.f,tower.hitFlash-elapsed);
        if (tower.health<=0 || !updateTower(tower,elapsed,foot,grounded,allies)) continue;
        auto& victim=enemies[*tower.victim];
        if (victim.towerHitCooldown>0) continue;
        victim.towerHitCooldown=hitRecovery;
        strike(*tower.victim,BuildingLevels::towerHit(tower.level,victim.level,victim.maxHealth()),terrain);
    }
    for (auto& enemy : enemies) {
        if (enemy.health <= 0) continue;
        if (allied(enemy.base)) {
            // Use the ordinary retreat path, even if a truce interrupted a siege.
            if (!enemy.isBuilding()) updateEnemy(enemy,terrain,foot,false,false,elapsed);
            else enemy.hitFlash=std::max(0.f,enemy.hitFlash-elapsed);
            continue;
        }
        if (enemy.isBuilding()) {
            enemy.hitFlash = std::max(0.0f,enemy.hitFlash-elapsed);
            if (enemy.kind != StrategyCampaign::Tower || !updateTower(enemy,elapsed,foot,grounded,allies)) continue;
        } else {
            enemy.marchTime-=elapsed;
            enemy.victim=chooseVictim(enemy,foot,playerHealth>0 && !player.isJumping(),allies);
            if (enemy.raiding) {
                if (enemy.victim && enemy.windup<=0 && enemy.strikeAnimation<=0) {
                    const auto point=*enemy.victim ? allies[*enemy.victim-1].position : foot;
                    // Do not chase a decoy away from the hall or fight through a wall.
                    if (distance(point,stronghold.position)>distance(enemy.position,stronghold.position)+55 ||
                        !clearPath(terrain,enemy.position,point,true)) enemy.victim.reset();
                    else enemy.siegeTarget=-1;
                }
                if (!enemy.victim) {
                    if (enemy.siegeTarget==-1 && (enemy.windup>0 || enemy.strikeAnimation>0))
                        updateEnemy(enemy,terrain,enemy.position,false,false,elapsed);
                    else if (siege(enemy,terrain,elapsed)) return;
                    continue;
                }
            }
        }
        auto* ally = enemy.victim && *enemy.victim != 0 ? &allies[*enemy.victim - 1] : nullptr;
        const auto destination = ally ? ally->position : foot;
        const bool canHit = StrategyCampaign::flying(enemy.kind) ? (ally != nullptr || !player.isJumping())
                                                                 : ally ? dry(terrain,destination) : grounded;
        if (!enemy.isBuilding() && !updateEnemy(enemy,terrain,destination,canHit,enemy.victim.has_value(),elapsed)) continue;
        const int damage = enemy.kind==StrategyCampaign::Tower
            ? BuildingLevels::towerHit(enemy.level,ally ? ally->level : heroLevel,ally ? ally->maxHealth : playerHealthLimit())
            : enemy.level + (enemy.isGolem() ? 1 : 0);
        if (ally) {
            if (ally->hitCooldown == 0) {
                ally->health = std::max(0,ally->health-damage);
                ally->hitCooldown = hitRecovery;
            }
            continue;
        }
        if (playerHitCooldown > 0 || playerHealth<=0) continue;
        playerHitCooldown = hitRecovery;
        playerHealth -= damage;
        if (playerHealth <= 0) {
            if (stronghold.isBuilding()) {
                playerHealth=0;
                knockedOut=25;
                target.reset();
                pendingStrike.reset();
                strikeVictim.reset();
                attackTime=0;
                contactAt=-1;
                continue;
            }
            player.setFootPosition(playerSpawn);
            for (auto& fighter : enemies) {
                if (fighter.health <= 0) continue;
                if (fighter.isBuilding()) {
                    fighter.shotTime = 0;
                    fighter.victim.reset();
                } else returnToPost(fighter);
            }
            for (auto& tower : friendlyTowers) tower.shotTime = 0;
            playerHealth = playerHealthLimit();
            attackTime = 0.0f;
            contactAt = -1;
            strikeVictim.reset();
            target.reset();
            return;
        }
    }
}

void SkeletonEncounter::renderEnemy(const Fighter& enemy, SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                 float zoom, float ox, float oy, bool marked) const {
    if (enemy.health <= 0) return;
    const float x = enemy.position.x * zoom + ox;
    const float y = (enemy.position.y - terrain.getElevationAtWorld(enemy.position.x, enemy.position.y)) * zoom + oy;
    const float scale = 2.0f * zoom;
    const bool selected = marked || (target && &enemies[*target] == &enemy);
    const auto tone=allied(enemy.base) ? StrategySprites::HealthTone::Friendly :
        selected ? StrategySprites::HealthTone::Gold : StrategySprites::HealthTone::Hostile;
    if (enemy.isBuilding()) {
        StrategyCampaign::Entity building;
        building.kind = enemy.kind;
        building.enemy = true;
        const SDL_Color tint = enemy.hitFlash > 0 ? SDL_Color{255, 171, 171, 255} : SDL_Color{255, 255, 255, 255};
        StrategySprites::UnitMotion appearance;
        appearance.level=enemy.level;
        atlas.draw(renderer, building, {x,y}, scale, tint, appearance);
        if (selected || enemy.health < enemy.maxHealth()) {
            const auto box = atlas.spriteBounds(enemy.kind,true,{x,y},scale);
            atlas.drawHealth(renderer,{x,box.y-std::max(2.0f,3.0f*zoom)},zoom,enemy.health,enemy.maxHealth(),tone);
        }
        return;
    }
    const bool swimming = !StrategyCampaign::flying(enemy.kind) && terrain.isWaterAt(enemy.position);
    const float bob = enemy.hitFlash > 0.0f && !enemy.isGolem() ? scale : 0;
    using StrategySprites::UnitClip;
    StrategySprites::UnitMotion motion{enemy.heading};
    if (swimming) {
        motion = {enemy.heading, enemy.walking ? UnitClip::Swim : UnitClip::SwimIdle,
                  enemy.isGolem() ? enemy.walkPhase : std::fmod(enemy.walkTime, 1.0f)};
    } else if (enemy.windup > 0 || enemy.strikeAnimation > 0) {
        motion = {enemy.heading,UnitClip::Attack,attackPhase(enemy)};
    } else if (enemy.walking) {
        motion = {enemy.heading, UnitClip::Walk, enemy.kind == StrategyCampaign::DarkMarshal ?
                  std::fmod(enemy.walkTime / 0.72f, 1.0f) : enemy.walkPhase};
    }

    motion.attackVariant=enemy.attackVariant;
    motion.look=enemy.look;
    motion.level=enemy.level;
    motion.idleSeconds=enemy.idleSeconds;
    if (motion.clip == UnitClip::Attack && !enemy.isGolem()) {
        const auto p = enemy.shotTarget;
        motion.attackTarget = SDL_FPoint{p.x*zoom+ox,
            (p.y-terrain.getElevationAtWorld(p.x,p.y)-aimHeight(enemy,terrain))*zoom+oy};
    }
    StrategyCampaign::Entity guard;
    guard.kind = enemy.kind;
    guard.enemy = true;
    const SDL_Color tint = enemy.windup > 0 ? SDL_Color{255, 189, 132, 255}
                         : enemy.hitFlash > 0 ? SDL_Color{255, 171, 171, 255} : SDL_Color{255, 255, 255, 255};
    atlas.draw(renderer, guard, {x, y-bob}, scale, tint, motion);

    const auto bounds = atlas.spriteBounds(enemy.kind, true, {x, y}, scale,enemy.look);
    // Attack bounds include empty space. Anchor the gauge just above the head.
    const float height=enemy.isGolem() ? 58.f : enemy.kind==StrategyCampaign::DarkMarshal ? 52.f :
                       swimming ? 28.f : 38.f;
    // Leave the raised visor, horns and the engine stacks visible under the bar.
    const float clearance=enemy.level==1 || swimming ? 0.f :
        enemy.kind==StrategyCampaign::DarkMarshal ? 10.f : 7.f;
    const float top=std::max(bounds.y,y-height*zoom)-clearance*zoom;
    atlas.drawHealth(renderer,{x,top-3*zoom},zoom,enemy.health,enemy.maxHealth(),tone);
}

float SkeletonEncounter::aimHeight(const Fighter& source, TileModel& terrain) const {
    // Both the attack sprite and tower shot aim at the torso, above the waterline when swimming.
    if (source.victim) {
        const auto index = *source.victim;
        if (source.base == 0 && index < enemies.size()) {
            const auto& foe = enemies[index];
            if (foe.isGolem() || foe.kind == StrategyCampaign::DarkMarshal || StrategyCampaign::flying(foe.kind))
                return 34.0f;
        } else if (index == 0) return terrain.isWaterAt(source.shotTarget) ? 12.0f : CharacterAnimation::torsoHeight;
        else if (index <= VillageRoster::home.size() && StrategyCampaign::flying(VillageRoster::home[index-1].kind))
            return 32.0f;
    }
    return terrain.isWaterAt(source.shotTarget) ? 12.0f : 22.0f;
}

void SkeletonEncounter::renderTowerShots(SDL_Renderer* renderer, TileModel& terrain, float zoom, float ox, float oy) const {
    const auto draw = [&](const Fighter& tower) {
        if (tower.health <= 0 || tower.shotTime <= 0) return;
        const auto start = tower.position;
        const auto end = tower.shotTarget;
        const float phase = 1.0f-tower.shotTime/towerFlight;
        const float top = start.y-terrain.getElevationAtWorld(start.x,start.y)-54;
        const float hit = end.y-terrain.getElevationAtWorld(end.x,end.y)-aimHeight(tower,terrain);
        const float x = std::round(std::lerp(start.x,end.x,phase)*zoom+ox);
        const float y = std::round((std::lerp(top,hit,phase)-36*phase*(1-phase))*zoom+oy);
        const float pixel = std::max(1.0f,std::round(zoom));
        const SDL_FRect outline{x-3*pixel,y-3*pixel,6*pixel,6*pixel};
        const SDL_FRect core{x-2*pixel,y-2*pixel,4*pixel,4*pixel};
        SDL_SetRenderDrawColor(renderer,31,25,39,255);
        SDL_RenderFillRect(renderer,&outline);
        if (tower.base == 0) SDL_SetRenderDrawColor(renderer,105,234,255,255);
        else SDL_SetRenderDrawColor(renderer,255,126,69,255);
        SDL_RenderFillRect(renderer,&core);
    };
    for (const auto& tower : friendlyTowers) draw(tower);
    for (const auto& enemy : enemies)
        if (enemy.kind == StrategyCampaign::Tower) draw(enemy);
}

void SkeletonEncounter::renderVineAttacks(SDL_Renderer* renderer, TileModel& terrain, const StrategySprites::Atlas& atlas,
                                          float zoom, float ox, float oy) const {
    for (const auto& enemy : enemies) {
        if (enemy.health <= 0 || enemy.kind != StrategyCampaign::DarkMarshal ||
            (enemy.windup <= 0 && enemy.strikeAnimation <= 0)) continue;
        const auto p = enemy.shotTarget;
        const float phase = attackPhase(enemy);
        constexpr float contact = StrategyCampaign::vineWindup/StrategyCampaign::vineDuration;
        atlas.drawVines(renderer, {p.x * zoom + ox,
            (p.y - terrain.getElevationAtWorld(p.x,p.y)) * zoom + oy}, zoom,
            phase<0.5f ? 2*phase*contact : std::lerp(contact,1.0f,2*phase-1));
    }
}

void SkeletonEncounter::renderPlayerEffects(SDL_Renderer* renderer, const Player& player,
                                            const StrategySprites::Atlas& atlas, float zoom, float ox, float oy) const {
    const auto foot = player.getVisualFootPosition();
    const float x = foot.x * zoom + ox, y = foot.y * zoom + oy;
    if (attackTime>0 && strikeVictim)
        player.renderImpact(renderer,{x,y},{impactFoot.x*zoom+ox,impactFoot.y*zoom+oy},impactHeight,zoom,heroLevel);
    if (playerHealth < playerHealthLimit()) {
        const float top=CharacterAnimation::heroBounds({x,y-player.getJumpHeight()*zoom},zoom).y-
            (heroLevel>1 ? 6*zoom : 0);
        atlas.drawHealth(renderer,{x,top-4*zoom},zoom,playerHealth,playerHealthLimit(),StrategySprites::HealthTone::Friendly);
    }
}

void SkeletonEncounter::performStrike(TileModel& terrain, Player& player, SDL_FPoint foot) {
    attack = std::exchange(pendingStrike, std::nullopt).value_or(Attack::Slash);
    const bool spin = attack == Attack::Spin;
    const float reach = spin ? spinRange : strikeRange;
    std::optional<std::size_t> closest;
    float best = reach;
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        const auto& enemy = enemies[i];
        if (allied(enemy.base) || !inReach(terrain,foot,enemy,best)) continue;
        closest = i;
        best = distance(foot,attackPoint(enemy,foot));
    }
    if (target && inReach(terrain,foot,enemies[*target],reach)) closest = target;
    const auto p = closest ? enemies[*closest].position : foot;
    strikeVictim=closest;
    const float delay=player.playAttack(spin, {p.x - foot.x, p.y - foot.y});
    attackTime=player.attackDuration();
    contactAt=attackTime-delay;
    updateStrike(terrain,foot,true);
}

void SkeletonEncounter::updateStrike(TileModel& terrain, SDL_FPoint foot, bool grounded) {
    const bool spin=attack==Attack::Spin;
    if (!grounded || (!spin && (!strikeVictim || enemies[*strikeVictim].health<=0))) {
        strikeVictim.reset();
        contactAt=-1;
        return;
    }
    if (strikeVictim) {
        const auto& victim=enemies[*strikeVictim];
        impactFoot=victim.position;
        impactFoot.y-=terrain.getElevationAtWorld(impactFoot.x,impactFoot.y);
        impactHeight=victim.isBuilding() || victim.isGolem() || StrategyCampaign::flying(victim.kind) ? 32.0f : 19.0f;
    }
    if (attackTime>contactAt) return;
    contactAt=-1;
    // A changed order never sends an already drawn strike to a different enemy.
    if (!spin && !inReach(terrain,foot,enemies[*strikeVictim],strikeRange)) {
        strikeVictim.reset();
        return;
    }
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        auto& enemy = enemies[i];
        if (spin ? !inReach(terrain,foot,enemy,spinRange) : strikeVictim!=i) continue;
        strike(i,heroLevel + (spin ? 1 : 0),terrain);
        if (spin) {
            enemy.windup = 0;
            enemy.cooldown = std::max(enemy.cooldown,0.32f);
        }
    }
}

bool SkeletonEncounter::updateEnemy(Fighter& enemy, TileModel& terrain, SDL_FPoint foot, bool grounded, bool canPursue, float elapsed) {
    if (enemy.walking || enemy.windup>0 || enemy.strikeAnimation>0) enemy.idleSeconds=0;
    else if (enemy.idleSeconds>=0) enemy.idleSeconds+=elapsed;
    enemy.walking = false;
    enemy.cooldown = std::max(0.0f,enemy.cooldown-elapsed);
    enemy.hitFlash = std::max(0.0f,enemy.hitFlash-elapsed);
    enemy.strikeAnimation = std::max(0.0f,enemy.strikeAnimation-elapsed);
    if (enemy.strikeAnimation > 0) return false;
    const bool flying = StrategyCampaign::flying(enemy.kind);
    const bool swimming = !flying && terrain.isWaterAt(enemy.position);
    const float gap = distance(foot,enemy.position);
    const bool marshal = enemy.kind == StrategyCampaign::DarkMarshal;
    const float range = marshal ? vineRange : flying ? 76.0f : enemy.kind == StrategyCampaign::Archer ? 92.0f : strikeRange;
    // Arrows and the marshal's beam can cross a drop. A melee fighter
    // must reach the target's level or stand on the connecting stair.
    const auto canHitAcross=[&] {
        return terrain.clearRay(enemy.position,foot,flying) &&
               (range>strikeRange || !terrain.crossesLedge(enemy.position,foot));
    };
    if (enemy.isGolem() && enemy.windup > 0) {
        // The raised foot cannot turn to hit a target that slipped behind Brummfels.
        enemy.windup -= elapsed;
        if (enemy.windup > 0) return false;
        // Show the sole-contact frame even when a slow update crossed it.
        enemy.strikeAnimation = stompDuration*(1.0f-stompContact);
        enemy.windup = 0;
        enemy.cooldown = enemy.strikeAnimation+0.25f;
        const float forward = enemy.heading.x*(foot.x-enemy.position.x)+enemy.heading.y*(foot.y-enemy.position.y);
        return canPursue && grounded && !swimming && forward >= 0 && gap <= strikeRange
            && clearPath(terrain,enemy.position,foot);
    }
    // A guard that hits its leash must return home before it can aggro again.
    if (!enemy.raiding && (distance(enemy.home,enemy.position) >= 155 || !canPursue || gap >= 170))
        enemy.retreating = true;
    if (enemy.retreating && distance(enemy.home,enemy.position) < 2) enemy.retreating = false;
    const bool engaging = !enemy.retreating && canPursue && (enemy.raiding ||
        (gap < detectionRange(enemy.kind) && distance(enemy.home,foot) <= 175));
    if (enemy.windup > 0) {
        // Even a missed blow finishes its animation. Vines stay on the marked ground.
        const bool canHit = engaging && grounded && !swimming;
        const bool reachable = canHit && !marshal && gap <= range && canHitAcross();
        if (reachable) {
            enemy.shotTarget = foot;
            enemy.heading = {foot.x-enemy.position.x,foot.y-enemy.position.y};
        }
        enemy.windup = std::max(0.0f,enemy.windup-elapsed);
        if (enemy.windup > 0) return false;
        enemy.strikeAnimation = attackDuration(enemy.kind,enemy.attackVariant,true)*0.5f;
        const float cooldown = marshal ? StrategyCampaign::vineCooldown : enemy.kind == StrategyCampaign::Archer ? 1.25f : 0.85f;
        enemy.cooldown = std::max(cooldown,enemy.strikeAnimation+0.2f);
        return canHit && (marshal ? distance(foot,enemy.shotTarget) <= vineHitRadius
            && canHitAcross() : reachable);
    }
    if (engaging && grounded && !swimming && gap <= range && canHitAcross()) {
        enemy.heading = {foot.x - enemy.position.x, foot.y - enemy.position.y};
        if (enemy.cooldown == 0) {
            enemy.attackVariant=enemy.isGolem() ? 0 : (enemy.attackVariant+1)%(marshal?5:3);
            enemy.windup = enemy.isGolem() ? stompDuration*stompContact : attackDuration(enemy.kind,enemy.attackVariant,true)*0.5f;
            enemy.shotTarget = foot;
        }
        return false;
    }
    const auto destination = engaging ? foot : enemy.home;
    const auto waypoint = enemy.raiding && !enemy.victim ? marchWaypoint(enemy,terrain,destination) :
        movementWaypoint(terrain,enemy.position,destination,true);
    const float remaining = distance(enemy.position,waypoint);
    if (remaining < 0.1f || enemy.hitFlash > 0) return false;
    const float speed = enemy.isGolem() ? 16.0f : (engaging ? 44.0f : 36.0f);
    const float step = std::min({remaining,elapsed * speed * (swimming ? 0.55f : 1.0f),9.0f});
    const SDL_FPoint next{std::lerp(enemy.position.x,waypoint.x,step/remaining),
                          std::lerp(enemy.position.y,waypoint.y,step/remaining)};
    if (clearPath(terrain,enemy.position,next,true)) {
        enemy.heading = {next.x - enemy.position.x, next.y - enemy.position.y};
        enemy.position = next;
        if (enemy.raiding && distance(enemy.position,enemy.marchPoint)<2) enemy.marchTime=0;
        enemy.walkTime += elapsed;
        const float advance = enemy.isGolem() ? step/16.0f : SpriteSequence::unitWalkAdvance(enemy.heading);
        enemy.walkPhase = std::fmod(enemy.walkPhase + advance, 1.0f);
        enemy.walking = true;
    }
    return false;
}

SDL_FPoint SkeletonEncounter::nextDryWaypoint(TileModel& terrain, SDL_FPoint from, SDL_FPoint to,
                                 const Fighter* building, bool allowWater) {
    // A stair may be well behind the unit or beyond a turn. Search past
    // the old nine-tile chase window, then skip only visible waypoints.
    const auto tile=TileModel::worldToTile(from.x,from.y);
    const auto target=TileModel::worldToTile(to.x,to.y);
    const int sx=int(std::floor(tile.x+.5f)), sy=int(std::floor(tile.y+.5f));
    const int gx=int(std::floor(target.x+.5f)), gy=int(std::floor(target.y+.5f));
    constexpr int margin=20, horizon=72;
    const int left=std::max({sx-horizon,std::min(sx,gx)-margin,0});
    const int top=std::max({sy-horizon,std::min(sy,gy)-margin,0});
    const int width=std::min({sx+horizon,std::max(sx,gx)+margin,TILE_SIZE-1})-left+1;
    const int height=std::min({sy+horizon,std::max(sy,gy)+margin,TILE_SIZE-1})-top+1;
    if (sx<0 || sy<0 || sx>=TILE_SIZE || sy>=TILE_SIZE) return from;
    const int start=(sy-top)*width+sx-left;
    const auto center=[&](int i){return TileModel::tileToWorld(left+i%width,top+i/width);};
    const auto clear=[&](SDL_FPoint a,SDL_FPoint b){return clearPath(terrain,a,b,allowWater);};
    struct Cell { int parent=-1, cost=0; };
    std::vector<Cell> path(width*height);
    using Entry=std::pair<int,int>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<>> open;
    const auto estimate=[&](int i) {return std::abs(left+i%width-gx)+std::abs(top+i/width-gy);};
    path[start].parent=start;
    open.emplace(estimate(start),start);
    int best=start;
    float closest=distance(from,to);
    while (!open.empty()) {
        const auto [score,i]=open.top();
        open.pop();
        if (score>path[i].cost+estimate(i)) continue;
        const auto p=center(i);
        const float gap=distance(p,to);
        if (gap<closest) { closest=gap; best=i; }
        if (building ? dry(terrain,p) && inReach(terrain,p,*building,strikeRange) :
                       gap<48 && clear(p,to)) { best=i; break; }
        for (int j : {i+1,i-1,i+width,i-width}) {
            if (j<0 || j>=width*height || std::abs(j%width-i%width)>1) continue;
            const int cost=path[i].cost+1;
            if (path[j].parent>=0 && path[j].cost<=cost) continue;
            const auto next=center(j);
            if (!clear(p,next) && !(i==start && clear(from,next))) continue;
            path[j]={i,cost};
            open.emplace(cost+estimate(j),j);
        }
    }
    while (best!=start && !clear(from,center(best))) best=path[best].parent;
    if (best==start && !clear(from,center(start))) return from;
    return center(best);
}

float SkeletonEncounter::distance(SDL_FPoint a, SDL_FPoint b) { return std::hypot(b.x - a.x, b.y - a.y); }

SDL_FPoint SkeletonEncounter::attackPoint(const Fighter& enemy, SDL_FPoint foot) {
    if (!enemy.isBuilding()) return enemy.position;
    // Stop just outside the solid foundation instead of pathing into its center.
    const float x = enemy.buildingHalfWidth + 1.0f, y = TileModel::structureHalfHeight + 1.0f;
    const auto p = enemy.position;
    return {std::clamp(foot.x,p.x-x,p.x+x), std::clamp(foot.y,p.y-y,p.y+y)};
}

bool SkeletonEncounter::inReach(TileModel& terrain, SDL_FPoint foot, const Fighter& enemy, float reach, bool allowWater) {
    const auto p = attackPoint(enemy,foot);
    return enemy.health > 0 && distance(foot,p) <= reach && terrain.clearRay(foot,p,allowWater)
        && (reach>spinRange || !terrain.crossesLedge(foot,p));
}

bool SkeletonEncounter::dry(TileModel& terrain, SDL_FPoint p) {
    const auto biome = terrain.getBiomeAtWorld(p.x, p.y);
    return biome != Biome::ROCK && !TileModel::isWaterBiome(biome) && terrain.canOccupy(p);
}

bool SkeletonEncounter::clearPath(TileModel& terrain, SDL_FPoint a, SDL_FPoint b, bool allowWater) {
    return !terrain.crossesLedge(a,b) && terrain.clearRay(a,b,allowWater);
}
