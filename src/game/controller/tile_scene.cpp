#include "tile_scene.h"
#include "game/i18n/language.h"
#include "map_camera.h"
#include "story_memory.h"
#include "scene_factory.h"
#include "game/view/upgrade_menu.h"
#include "game/view/defeat_shot.h"
#include "game/view/sunrise.h"
#include <fstream>
#include <numbers>

// A nearby waypoint can still be the last turn before a stair. Apply the
// arrival tolerance only at the destination, or stop if there is no route.
static bool endOfRoute(SDL_FPoint foot, SDL_FPoint next, SDL_FPoint goal) {
    const float gap=std::hypot(next.x-foot.x,next.y-foot.y);
    return gap<=.01f || (next.x==goal.x && next.y==goal.y && gap<2.f);
}

TileScene::TileScene(SDL_Renderer* r, SceneManager& sm, const Selection &selection,
                     StrategySprites::Atlas::Preparation* prepared)
    : renderer(r),
      sceneManager(sm),
      tileModel(selection),
      tileRenderer(renderer, tileModel),
      campArt(renderer,-1,prepared),
      dummyEvent(),
      mouse(camera),
      ui(renderer),
      joystick(80.0f)
{
    region=selection;
    tileRenderer.setQuality(sm.settings.quality);
    mapUI.addButton(i18n::tr("HEIMAT"), [this] { leaveOverview(); focusVillage(0); });
    endingUI.addButton(i18n::tr("NEU BEGINNEN"), [this] { restartRegion(); });
    endingUI.addButton(i18n::tr("WELT"), [this] { returnToWorld(); });
    player = std::make_unique<Player>(renderer, &tileModel);
    if (!prepared) populateVillage();
}

void TileScene::populateVillage() {
    // Reserve existing construction before finding a new home for each barracks.
    std::ifstream saved;
    std::string version;
    std::vector<IsoBases::Placement> sites;
    if (!sceneManager.villageDirectory.empty()) {
        villageSave=sceneManager.villagePath(region.regionId());
        std::error_code error;
        if (std::filesystem::exists(villageSave,error)) saved.open(villageSave);
        if (error || saved.fail() || (saved.is_open() && !readLayout(saved,version,sites))) {
            SDL_Log("Could not read village layout. Leaving the original save untouched.");
            villageSave.clear();
            saved.close();
            sites.clear();
        }
    }
    // Existing layouts must keep their original foundations, railways and trees.
    const auto start=bases.findStart(tileModel,sites,spaciousVillage);
    bool placed=start && player->setFootPosition(*start);
    if (!placed) placed=bases.place(tileModel,player->getFootPosition(),sites);
    if (!placed) {
        villageSave.clear();
        SDL_Log("No connected site for the three villages");
        // Without a village there is no drop-down to return to the world.
        ui.addButton(i18n::tr("ZURUECK"), [this] { returnToWorld(); });
        bases={};
    } else {
        heroSpawn=player->getFootPosition();
        skeleton.setPlayerSpawn(heroSpawn);
        const auto deploy=[&](int base, const auto& roster) {
            for (std::size_t i=0;i<roster.size();++i)
                skeleton.addFighter(bases.enemyPosts[base-1][i],roster[i].kind,roster[i].look,base);
        };
        deploy(1,VillageRoster::marshal);
        deploy(2,VillageRoster::golem);
        for (const auto& building:bases.buildings)
            if (building.kind==StrategyCampaign::Hall) houses[building.base]=building.foot;
        tileModel.levelVillages(houses,spaciousVillage);
        std::array<SDL_FPoint,3> mines{};
        for (const auto& building : bases.buildings) {
            const auto [kind,foot,enemy,base]=building;
            registerBuilding(building);
            if (enemy) upgrades.addSite(building);
            if (!enemy && kind==StrategyCampaign::Tower) skeleton.addFriendlyTower(foot);
            if (kind==StrategyCampaign::Mine) mines[base]=foot;
            if (kind==StrategyCampaign::Workshop) barracks[base]=foot;
            if (kind==StrategyCampaign::Depot) depots[base]=foot;
        }
        for (int base=0;base<3;++base) {
            auto& rail=rails.emplace_back();
            auto route=MineRoute::plan(tileModel,bases,mines[base],depots[base]);
            if (rail.build(renderer,tileModel,std::move(route))) rail.clearGround(tileRenderer,tileModel);
            else {
                SDL_Log("Could not connect the starting mine in village %d",base);
                supplies.disconnect(base);
            }
        }
        startTrade();
        supplies.update(0,bases,skeleton);
        allyOrders.resize(bases.allies.size());
        for (const auto& post : bases.allies) {
            const int hp=SkeletonEncounter::Defender::startingHealth(post.kind);
            defenders.push_back({post.foot,hp,hp});
        }
        if (region.active) skeleton.defend(houses[0]);
        initialBuildings=bases.buildings.size();
        if (saved.is_open() && !restoreVillage(saved,version,sites)) {
            SDL_Log("Could not load village data. Leaving the original save untouched.");
            villageSave.clear();
        }
        if (region.active && sceneManager.chronicle!=SceneManager::Disabled) {
            loadStoryArt();
            if (tale) skeleton.setTruces(tale->allies());
            if (!tale && !villageSave.empty()) {
                std::ifstream old(sceneManager.villageDirectory/"story"/"pulse.txt");
                FourthBeat progress;
                if (old && progress.read(old)) legacyTale=progress;
            }
        }
        for (const auto& rail : rails) supplies.appendRail(rail.trafficPath());
        supplies.update(0,bases,skeleton);
    }
    int width = 640, height = 480;
    SDL_GetRenderOutputSize(renderer,&width,&height);
    const auto foot = player->getVisualFootPosition();
    camera.offsetX = width * 0.43f - foot.x;
    camera.offsetY = height * 0.55f - foot.y;
    if (placed) focusVillage(0);
}

TileScene::~TileScene() {
    saveVillage();
}

void TileScene::registerBuilding(const IsoBases::Placement& building) {
    const auto [kind,foot,enemy,base]=building;
    tileModel.addStructureFootprint(foot,building.buildingHalfWidth());
    tileModel.reserveTrees(foot,building.buildingHalfWidth()+8,24);
    // Keep tree crowns out of the foundation and its patch of shaded ground.
    const auto anchor=projectFoot(foot);
    const auto box=campArt.spriteBounds(kind,enemy,anchor,2);
    tileRenderer.reserveGround({box.x,anchor.y-12,box.w,12+box.h*0.36f});
    if (initialBuildings && enemy) rivalSites.push_back(&building-bases.buildings.data());
    if (!enemy && kind==StrategyCampaign::BuilderHut)
        for (bool red : {false,true}) builders.emplace_back(buildingSlot(building),foot,red);
}

void TileScene::handleEvent(SDL_Event& event) {
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) storyPaused=true;
    if (event.type==SDL_EVENT_WINDOW_FOCUS_GAINED) storyPaused=false;
    if (!reading) cameraPan.handleEvent(event,sceneManager.settings.camera);
    // Touches have their own controls; ignore SDL's duplicate mouse events here.
    if (((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
         && event.button.which == SDL_TOUCH_MOUSEID)
        || (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID)) return;

    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

    if (fallFrame>0) {
        if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) saveVillage();
        if (event.type==SDL_EVENT_FINGER_UP || event.type==SDL_EVENT_FINGER_CANCELED) {
            mouse.handleTouch(event,winW,winH,MapViewport{winW,winH}.villageMinimum());
#if GAME_MOBILE
            joystick.handleEvent(event,float(winW),float(winH));
#endif
        }
        return;
    }
    if (finished()) return handleEnding(event,winW,winH);
    if (!overview && storyFrame && storyEvent(event,winW,winH)) return;
    if (!bases.buildings.empty() && event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        !(event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        const auto action=sceneManager.settings.shortcut(event.key.scancode);
        if (action==GameSettings::Map) {
            if (overview) return leaveOverview();
            if (region.active) return showOverview();
        } else if (action!=GameSettings::ShortcutCount) {
            if (overview) leaveOverview();
            dragStart.reset();
            panStart.reset();
            draggingSelection=false;
            return toggleVillageMenu(action,winW,winH);
        }
    }
    const MapViewport view{winW,winH};
    if (overview) {
        // Keep the displayed map under the cursor and process this same event below.
        // On small screens the overview can already be wider than the playable zoom limit.
        const bool zoom=event.type==SDL_EVENT_MOUSE_WHEEL &&
            (event.wheel.y>0 || (event.wheel.y<0 && camera.zoom>view.villageMinimum()));
        const bool pan=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button==SDL_BUTTON_MIDDLE;
        if (!zoom && !pan) return handleOverview(event,winW,winH);
        if (pan && camera.zoom<view.villageMinimum())
            camera.zoomAt(view.villageMinimum(),event.button.x,event.button.y);
        overview=false;
        freeCam=true;
    }

#if GAME_MOBILE
    joystick.updateLayout(static_cast<float>(winW), static_cast<float>(winH));

    // Let an existing stick gesture finish, but keep the upgrade cards tappable.
    const bool start=event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
    if ((!panel.active() || !start) &&
        joystick.handleEvent(event, static_cast<float>(winW), static_cast<float>(winH))) {
        return;
    }
#endif

    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    switch (event.type) {
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            pointer={-1,-1};
            hovered.reset();
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            pointer={-1,-1};
            hovered.reset();
            saveVillage();
            dragStart.reset();
            panStart.reset();
            draggingSelection=false;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (event.key.scancode==SDL_SCANCODE_ESCAPE) {
                if (panel.active()) {
                    panel.close();
                    proposal.reset();
                    break;
                }
                noticeTime=0;
                selected={0};
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event,view.villageMinimum());
            view.limitVillage(camera,tileModel);
            pointer={event.wheel.mouse_x,event.wheel.mouse_y};
            // A click can follow the wheel event before the next render.
            if (hovered) hovered=buildingAt(pointer,winW,winH,true);
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            pointer={-1,-1};
            hovered.reset();
            const auto tap=mouse.handleTouch(event,winW,winH,view.villageMinimum());
            view.limitVillage(camera,tileModel);
            if (tap)
                handleWorldClick({static_cast<float>(tap->screenX),static_cast<float>(tap->screenY)},Click::Touch,true);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            pointer={event.button.x,event.button.y};
            if (event.button.button==SDL_BUTTON_LEFT) {
                dragStart=pointer;
                draggingSelection=false;
            } else if (event.button.button==SDL_BUTTON_MIDDLE || event.button.button==SDL_BUTTON_RIGHT) {
                panStart=pointer;
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            pointer={event.motion.x,event.motion.y};
            if (!panel.active() && dragStart &&
                std::hypot(pointer.x-dragStart->x,pointer.y-dragStart->y)>6)
                draggingSelection=true;
            if (panStart && (event.motion.state & (SDL_BUTTON_MMASK | SDL_BUTTON_RMASK))) {
                panel.following=-1;
                camera.offsetX+=event.motion.xrel;
                camera.offsetY+=event.motion.yrel;
                view.limitVillage(camera,tileModel);
                freeCam=true;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            pointer={event.button.x,event.button.y};
            if (event.button.button==SDL_BUTTON_LEFT && dragStart) {
                const bool add=(SDL_GetModState() & (SDL_KMOD_SHIFT | SDL_KMOD_CTRL))!=0;
                if (draggingSelection) {
                    selectGroup({std::min(dragStart->x,pointer.x),std::min(dragStart->y,pointer.y),
                                 std::abs(dragStart->x-pointer.x),std::abs(dragStart->y-pointer.y)},add);
                } else handleWorldClick(pointer,Click::Mouse,add);
                dragStart.reset();
                draggingSelection=false;
            } else if (panStart) {
                if (event.button.button==SDL_BUTTON_RIGHT && std::hypot(pointer.x-panStart->x,pointer.y-panStart->y)<=6)
                    handleWorldClick(pointer,Click::Order);
                panStart.reset();
            }
            break;
        }
        default:
            break;
    }
}

SDL_FPoint TileScene::projectFoot(SDL_FPoint foot) {
    foot.y -= tileModel.getElevationAtWorld(foot.x,foot.y);
    return foot;
}

void TileScene::focusVillage(int base) {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    const auto hall=projectFoot(houses[base]);
    camera.offsetX=w*0.5f-hall.x*camera.zoom;
    camera.offsetY=h*0.48f-(hall.y+26)*camera.zoom;
    freeCam=true;
    hovered.reset();
    panel.close();
    proposal.reset();
}

void TileScene::toggleVillageMenu(GameSettings::Shortcut action, int w, int h) {
    using U=VillageUpgrades;
    const bool closing=(action==GameSettings::Build && panel.buildingActive()) ||
        (action==GameSettings::Trade && panel.trading) ||
        (panel.upgrading && (action==GameSettings::Barracks ? panel.upgrading->tab==U::Squad :
                             action==GameSettings::Village && panel.upgrading->tab==U::Village));
    hovered.reset();
    panel.close();
    proposal.reset();
    if (closing) return;
    if (action==GameSettings::Build) panel.building=true;
    else if (action==GameSettings::Trade) panel.trading=true;
    else if (action==GameSettings::Village) chooseUpgrade({U::Village,0},w,h);
    else {
        const int slot=selected.size()==1 && !builderSelected() ? static_cast<int>(*selected.begin()) : 0;
        chooseUpgrade({U::Squad,slot},w,h);
    }
}

bool TileScene::handleVillageClick(SDL_FPoint screen, bool touch) {
    if (bases.buildings.empty()) return false;
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    const auto layout=VillagePanel::layout(w,h);
    if (storyFrame && storyClick(screen,w,h)) return true;
    const auto hit=[&](SDL_FRect r){return SDL_PointInRectFloat(&screen,&r);};
    if (hit(layout.menu())) {
        const bool open=!panel.menuOpen;
        hovered.reset();
        panel.close();
        proposal.reset();
        panel.menuOpen=open;
        return true;
    }
    if (hit(layout.stock()) || hit(layout.selection())) return true;
    for (int base=0;base<3;++base) {
        if (hit(layout.village(base))) { focusVillage(base); return true; }
    }
    if (panel.menuOpen) {
        if (hit(layout.workshop())) toggleVillageMenu(GameSettings::Barracks,w,h);
        else if (hit(layout.build())) toggleVillageMenu(GameSettings::Build,w,h);
        else if (hit(layout.levels())) toggleVillageMenu(GameSettings::Village,w,h);
        else if (hit(layout.trade())) toggleVillageMenu(GameSettings::Trade,w,h);
        else if (hit(layout.overview())) showOverview();
        else if (hit(layout.world())) returnToWorld();
        else panel.close();
        return true;
    }
    if (panel.upgrading) {
        handleUpgradeClick(screen,w,h);
        return true;
    }
    if (panel.trading) {
        if (hit(layout.upgrade())) supplies.upgradeMarket();
        else if (!hit(layout.ledger(0,225))) panel.close();
        else for (int i=0;i<3;++i) {
            if (!hit(layout.route(i))) continue;
            if (hit(layout.toggle(i))) supplies.toggleTrader(i);
            else if (!roads[i].path.points.empty()) followTrader(i);
            break;
        }
        return true;
    }
    if (panel.building) {
        panel.close();
        for (std::size_t i=0;i<panel.choices.size();++i) {
            if (!hit(layout.option(static_cast<int>(i)))) continue;
            panel.placement=panel.choices[i];
            pointer={-1,-1};
            break;
        }
        return true;
    }
    if (panel.placement) {
        if (hit(layout.message())) return true;
        const bool same=survey(screen);
        if (!touch || (panel.touchPreview && same)) buildAtSurvey();
        else {
            panel.touchPreview=true;
            pointer={-1,-1};
        }
        return true;
    }
    if (!touch && hovered && hovered->actions.contains(screen) && !obscuredUnitAt(screen)) {
        const VillageUpgrades::Target target{VillageUpgrades::Village,hovered->slot};
        if (hit(hovered->actions.info) || (hit(hovered->actions.upgrade) && !upgrades.buy(target)))
            chooseUpgrade(target,w,h);
        hovered.reset();
        return true;
    }
    return false;
}

void TileScene::handleWorldClick(SDL_FPoint screen, Click source, bool additive) {
    const bool forceOrder=source==Click::Order;
    if (forceOrder && panel.active()) {
        panel.close();
        proposal.reset();
        return;
    }
    if (!forceOrder && handleVillageClick(screen,source==Click::Touch)) return;
    const SDL_FPoint click{(screen.x-camera.offsetX)/camera.zoom,(screen.y-camera.offsetY)/camera.zoom};
    const auto enemy = skeleton.targetAt(click.x,click.y,tileModel,&campArt,forceOrder);
    if (!forceOrder) {
        std::optional<std::size_t> own;
        float best = std::numeric_limits<float>::infinity(), depth = 0;
        const auto pick = [&](std::size_t index, SDL_FPoint foot, SDL_FRect box) {
            if (!SDL_PointInRectFloat(&click,&box)) return;
            const float gap = std::hypot(click.x-foot.x,click.y-(box.y+box.h*0.5f));
            if (gap < best) { best = gap; own = index; depth = foot.y; }
        };
        const auto hero = player->getVisualFootPosition();
        if (skeleton.remainingPlayerHealth()) pick(0,hero,CharacterAnimation::heroBounds(hero,1));
        for (std::size_t i = 0; i < bases.allies.size(); ++i) {
            if (defenders[i].health <= 0) continue;
            const auto& ally = bases.allies[i];
            const auto foot = allyVisualFoot(i);
            auto box = campArt.spriteBounds(ally.kind,false,foot,2.0f,VillageRoster::home[i].look);
            box.h += 5.0f;
            pick(i+1,foot,box);
        }
        if (const auto worker=builderAt(screen)) {
            const auto foot=projectFoot(builders[*worker].position);
            const float gap=std::hypot(click.x-foot.x,click.y-foot.y+17);
            if (gap<best) { own=firstBuilder()+*worker; depth=foot.y; }
        }
        const auto obscured=obscuredUnitAt(screen);
        if (obscured) own=obscured;
        const auto* hostile = enemy ? &skeleton.fighters()[*enemy] : nullptr;
        if (own && (obscured || !hostile || hostile->isBuilding() || depth >= projectFoot(hostile->position).y)) {
            noticeTime=0;
            hovered.reset();
            if (!additive) selected={*own};
            else if (!selected.erase(*own)) selected.insert(*own);
            if (*own>=firstBuilder() && selected.contains(*own))
                showRepairNotice(i18n::tr("KLICKE AUF BODEN, BAUM ODER BESCHAEDIGTES GEBAEUDE"));
            return;
        }
    }

    if (!enemy && builderSelected() && (handleRepairClick(screen) || handleTreeClick(click))) return;
    if (!forceOrder && !enemy && openBuildingAt(screen,source==Click::Touch)) return;
    orderGroup(enemy,TileModel::clampWorldFoot(tileModel.groundAtProjection(click)));
}

void TileScene::orderGroup(std::optional<std::size_t> enemy, SDL_FPoint point) {
    // Builders share ground formations, but do not occupy attack positions.
    const auto begin=skeleton.remainingPlayerHealth() ? selected.begin() : selected.upper_bound(0);
    const auto end=enemy ? selected.lower_bound(firstBuilder()) : selected.end();
    const int count=static_cast<int>(std::distance(begin,end));
    if (builderSelected()) {
        noticeTime=0;
        if (!count) showRepairNotice(i18n::tr("BAUARBEITER KOENNEN NICHT ANGREIFEN"));
    }
    if (!count) return;
    const int columns=static_cast<int>(std::ceil(std::sqrt(count)));
    const int rows=(count+columns-1)/columns;
    int slot=0;
    for (auto it=begin;it!=end;++it) {
        const auto i=*it;
        std::optional<SDL_FPoint> destination;
        if (!enemy) {
            const int row=slot/columns, width=std::min(columns,count-row*columns);
            const auto goal=TileModel::clampWorldFoot({point.x+40*(slot%columns-(width-1)*0.5f),
                                                       point.y+32*(row-(rows-1)*0.5f)});
            destination=tileModel.canOccupy(goal) ? goal : point;
            if (i>=firstBuilder()) {
                auto& worker=builders[i-firstBuilder()];
                const bool offset=destination->x!=point.x || destination->y!=point.y;
                if (!worker.moveTo(*destination,tileModel) && !(offset && worker.moveTo(point,tileModel)))
                    showRepairNotice(i18n::tr("KEIN FREIER LANDWEG"));
                ++slot;
                continue;
            }
        }
        interaction.interrupt(i);
        if (gestures.figures[i].facing) gestures={};
        if (i==0) {
            skeleton.setTarget(enemy);
            heroDestination=destination;
        } else {
            auto& order=allyOrders[i-1];
            order.enemy=enemy;
            order.destination=destination;
            order.approachOffset={};
            if (enemy && count>1) {
                // Spread a squad around the target, keeping ranged fliers in the outer ring.
                const auto& foe=skeleton.fighters()[*enemy];
                const float angle=2*std::numbers::pi_v<float>*slot/count;
                const float radius=StrategyCampaign::flying(bases.allies[i-1].kind) ? 70.0f : SkeletonEncounter::strikeRange-4;
                const float height=foe.isBuilding() ? TileModel::structureHalfHeight : 0;
                order.approachOffset={(radius+foe.buildingHalfWidth)*std::cos(angle),(radius+height)*std::sin(angle)};
            }
        }
        ++slot;
    }
}

void TileScene::selectGroup(SDL_FRect area, bool additive) {
    noticeTime=0;
    hovered.reset();
    if (!additive) selected.clear();
    for (std::size_t i=0;i<=defenders.size();++i) {
        if (i ? defenders[i-1].health<=0 : !skeleton.remainingPlayerHealth()) continue;
        const auto foot=i ? allyVisualFoot(i-1) : player->getVisualFootPosition();
        const SDL_FPoint center{foot.x*camera.zoom+camera.offsetX,(foot.y-20)*camera.zoom+camera.offsetY};
        if (SDL_PointInRectFloat(&center,&area)) selected.insert(i);
    }
    for (std::size_t i=0;i<builders.size();++i) {
        auto center=workerFoot(builders[i].position);
        center.y-=17*camera.zoom;
        if (SDL_PointInRectFloat(&center,&area)) selected.insert(firstBuilder()+i);
    }
}

void TileScene::updateAllies(float elapsed) {
    using StrategySprites::UnitClip;
    for (std::size_t i = 0; i < bases.allies.size(); ++i) {
        auto& ally = defenders[i];
        if (ally.health <= 0) continue;
        auto& order = allyOrders[i];
        auto next = ally.position;
        const auto kind=bases.allies[i].kind;
        const bool flying=StrategyCampaign::flying(kind);
        const bool wasSwimming = !flying && tileModel.isWaterAt(ally.position);
        // Returning to rest starts at the neutral pose, even midway through the global gesture cycle.
        if (order.motion.clip!=UnitClip::Idle) order.motion.idleSeconds=0;
        else if (order.motion.idleSeconds>=0) order.motion.idleSeconds+=elapsed;
        if (order.enemy) {
            const auto& target=skeleton.fighters()[*order.enemy];
            if (target.health<=0 || skeleton.allied(target.base)) order.enemy.reset();
        }
        if (!order.enemy && !order.destination) {
            // Idle troops retaliate against watchtowers within weapon reach.
            // Never interrupt a move order or chase a distant tower on their own.
            float nearest=std::numeric_limits<float>::infinity();
            for (std::size_t j=0;j<skeleton.fighters().size();++j) {
                const auto& foe=skeleton.fighters()[j];
                if (foe.health<=0 || (!foe.raiding && foe.kind!=StrategyCampaign::Tower)) continue;
                const float gap=std::hypot(foe.position.x-ally.position.x,foe.position.y-ally.position.y);
                if (gap<nearest && skeleton.canStrike(j,ally.position,tileModel,AllyAttack::reach(kind),flying)) {
                    order.enemy=j;
                    nearest=gap;
                }
            }
        }
        auto& attack=order.attack;
        const bool hold=attack.engage(elapsed,kind,ally,order.enemy,skeleton,tileModel);
        if (attack.phase<1) {
            order.motion.heading={attack.target.x-ally.position.x,attack.target.y-ally.position.y};
            order.motion.clip=UnitClip::Attack;
            order.motion.phase=attack.phase;
            order.motion.attackVariant=attack.variant();
            continue;
        }
        if (!hold && order.enemy) {
            const auto index = *order.enemy;
            const auto offset=order.approachOffset;
            const auto target=skeleton.fighters()[index].position;
            const SDL_FPoint flank{target.x+offset.x,target.y+offset.y};
            if ((offset.x || offset.y) && tileModel.canOccupy(flank)
                && skeleton.canStrike(index,flank,tileModel,AllyAttack::reach(kind),flying))
                next=SkeletonEncounter::movementWaypoint(tileModel,ally.position,flank,true);
            else next=skeleton.approach(index,ally.position,tileModel,true);
        } else if (!hold && order.destination) {
            next = SkeletonEncounter::movementWaypoint(tileModel,ally.position,*order.destination,true);
            if (endOfRoute(ally.position,next,*order.destination)) order.destination.reset();
        }
        const float dx = next.x-ally.position.x, dy = next.y-ally.position.y;
        const float gap = std::hypot(dx,dy);
        if (gap > 0.01f) {
            const float fraction = std::min(1.0f,elapsed*(wasSwimming ? 41.0f : 74.0f)/gap);
            SDL_FPoint step{ally.position.x+dx*fraction,ally.position.y+dy*fraction};
            // Steer sideways around nearby squad mates. Never force a blocked
            // sidestep or push a stationary unit out of reach of its target.
            if (gap>12.0f) {
                const SDL_FPoint side{-dy/gap,dx/gap};
                float drift=0;
                const auto avoid=[&](SDL_FPoint other) {
                    const float x=step.x-other.x, y=step.y-other.y;
                    const float separation=std::hypot(x,y);
                    if (separation>=36 || x*dx+y*dy>0) return;
                    drift+=std::copysign(1-separation/36,x*side.x+y*side.y);
                };
                avoid(player->getFootPosition());
                for (std::size_t j=0;j<defenders.size();++j)
                    if (j!=i && defenders[j].health>0) avoid(defenders[j].position);
                drift=std::clamp(drift,-1.0f,1.0f)*gap*fraction;
                const SDL_FPoint spaced{step.x+side.x*drift,step.y+side.y*drift};
                if (tileModel.canOccupy(spaced) && !tileModel.crossesLedge(ally.position,spaced)) step=spaced;
            }
            if (!tileModel.canOccupy(step) || tileModel.crossesLedge(ally.position,step)) {
                order.motion.clip = wasSwimming ? UnitClip::SwimIdle : UnitClip::Idle;
                order.destination.reset();
                continue;
            }
            ally.position = step;
            const bool swimming = !flying && tileModel.isWaterAt(ally.position);
            const float advance = swimming ? elapsed : SpriteSequence::unitWalkAdvance({dx*fraction,dy*fraction});
            order.walkPhase = std::fmod(order.walkPhase+advance,1.0f);
            order.motion = {{dx,dy},swimming ? UnitClip::Swim : UnitClip::Walk,order.walkPhase};
        } else {
            order.motion.clip = wasSwimming ? UnitClip::SwimIdle : UnitClip::Idle;
            order.walkPhase = 0;
        }
    }
}

SDL_FPoint TileScene::allyVisualFoot(std::size_t index) {
    const auto foot=projectFoot(defenders[index].position);
    const auto offset=gestures.figures[index+1].flight;
    return {foot.x+offset.x,foot.y+offset.y};
}

void TileScene::updateInteractions(float elapsed) {
    if (!captureScene.empty() || !friendArt.get(renderer)) return;
    FriendlyInteraction::Cast cast{};
    cast[0]={player->getFootPosition(),skeleton.remainingPlayerHealth()>0 && !heroDestination && !player->hasMoveInput() && !player->isMoving() &&
        !player->isJumping() && !player->isSwimming() && !player->isDiving() && !player->isEnteringWater() &&
        !player->isLeavingWater() && !skeleton.playerInCombat()};
    for (std::size_t i=0;i<defenders.size();++i) {
        const auto& ally=defenders[i];
        const auto& order=allyOrders[i];
        cast[i+1]={ally.position,ally.health>0 && ally.hitCooldown<=0 && !order.destination && !order.enemy &&
            order.motion.clip==StrategySprites::UnitClip::Idle && order.attack.cooldown<=0};
    }
    for (auto& actor : cast)
        if (actor.idle && skeleton.threatened(actor.foot)) actor.idle=false;
    interaction.update(elapsed,cast,tileModel);
    if (const auto& pair=interaction.active()) {
        const auto foot=[&](std::size_t slot) {
            return slot ? projectFoot(cast[slot].foot) : player->getVisualFootPosition();
        };
        gestures.animate(*pair,foot(pair->first),foot(pair->second));
        // Resume each personal idle from a neutral pose, still facing the partner.
        for (auto slot : {pair->first,pair->second}) {
            const float direction=gestures.figures[slot].facing;
            if (!slot) player->faceWhileIdle(direction);
            else {
                auto& motion=allyOrders[slot-1].motion;
                motion.heading={direction,0};
                motion.idleSeconds=0;
            }
        }
    } else gestures={};
}

void TileScene::drawSelection(SDL_FPoint foot) {
    if (fallFrame>0) return;
    const float size=std::max(.55f,camera.zoom);
    const SDL_FRect source{0,0,40,14}, marker{foot.x-20*size,foot.y-7*size,40*size,14*size};
    SDL_RenderTexture(renderer,commandArt.get(),&source,&marker);
}

TileScene::UnitMarker TileScene::markerFor(std::size_t slot) {
    if (slot>=firstBuilder()) {
        const auto p=builders[slot-firstBuilder()].position;
        const auto foot=projectFoot(p);
        return markerAt(p,foot,{foot.x-14,foot.y-35,28,35});
    }
    const auto p=slot ? defenders[slot-1].position : player->getFootPosition();
    const auto foot=slot ? allyVisualFoot(slot-1) : player->getVisualFootPosition();
    const auto box=slot ? campArt.spriteBounds(bases.allies[slot-1].kind,false,foot,2,VillageRoster::home[slot-1].look)
                        : CharacterAnimation::heroBounds(foot,1);
    return markerAt(p,foot,box);
}

TileScene::UnitMarker TileScene::markerAt(SDL_FPoint p,SDL_FPoint foot,SDL_FRect box) {
    const SDL_FPoint body{foot.x,box.y+box.h*.55f};
    const auto screen=[&](SDL_FPoint point) {
        return SDL_FPoint{point.x*camera.zoom+camera.offsetX,point.y*camera.zoom+camera.offsetY};
    };
    UnitMarker result{screen({foot.x,box.y-10})};
    // Match the painter's order. Only live buildings in front can hide this unit.
    const auto covers=[&](auto kind,SDL_FPoint base,bool hostile) {
        if (base.y<=p.y) return false;
        const auto bounds=campArt.spriteBounds(kind,hostile,projectFoot(base),2);
        return SDL_PointInRectFloat(&body,&bounds);
    };
    const bool hidden=std::any_of(bases.buildings.begin(),bases.buildings.end(),[&](const auto& b) {
        if (b.enemy || !upgrades.health({VillageUpgrades::Village,buildingSlot(b)}).first)
            return false;
        return covers(b.kind,b.foot,false);
    }) || std::any_of(skeleton.fighters().begin(),skeleton.fighters().end(),[&](const auto& f) {
        return f.health>0 && f.isBuilding() && covers(f.kind,f.position,true);
    });
    if (hidden) {
        const auto center=screen(body);
        const float k=std::clamp(camera.zoom,1.f,2.f);
        result.eye={center.x-7*k,center.y-5.5f*k,14*k,11*k};
    }
    return result;
}

std::optional<std::size_t> TileScene::obscuredUnitAt(SDL_FPoint screen) {
    std::optional<std::size_t> hit;
    float nearest=std::numeric_limits<float>::infinity();
    for (std::size_t i=0;i<firstBuilder()+builders.size();++i) {
        if (i<firstBuilder() && (i ? defenders[i-1].health<=0 : !skeleton.remainingPlayerHealth())) continue;
        const auto eye=markerFor(i).eye;
        if (!eye.w) continue;
        const float gap=std::hypot(screen.x-eye.x-eye.w/2,screen.y-eye.y-eye.h/2);
        if (gap<std::max(11.f,eye.w*.6f) && gap<nearest) { hit=i; nearest=gap; }
    }
    return hit;
}

void TileScene::drawUnitMarkers() {
    const float k=std::clamp(camera.zoom,.8f,1.7f);
    const SDL_FRect arrow{0,16,15,10}, eye{18,16,14,11};
    const auto draw=[&](UnitMarker marker,bool active) {
        if (marker.eye.w) SDL_RenderTexture(renderer,commandArt.get(),&eye,&marker.eye);
        if (active) {
            const SDL_FRect dest{marker.head.x-7.5f*k,marker.head.y-10*k,15*k,10*k};
            SDL_RenderTexture(renderer,commandArt.get(),&arrow,&dest);
        }
    };
    for (std::size_t i=0;i<=defenders.size();++i) {
        if (i ? defenders[i-1].health<=0 : !skeleton.remainingPlayerHealth()) continue;
        draw(markerFor(i),selected.contains(i));
    }
    for (std::size_t i=firstBuilder();i<firstBuilder()+builders.size();++i)
        draw(markerFor(i),selected.contains(i));
}

bool TileScene::combatMusic() const {
    if (finished()) return false;
    if (reading) return !legacyTale && ((tale->step>=FourthBeat::Order && tale->step<=FourthBeat::Clash) ||
        tale->step==FourthBeat::Stomp || tale->step==FourthBeat::Rattle ||
        (tale->step>=FourthBeat::Wheel && tale->step<=FourthBeat::Loop) || tale->step==FourthBeat::Latch);
    if (skeleton.playerInCombat()) return true;
    for (std::size_t i=0;i<allyOrders.size();++i) {
        const auto& order=allyOrders[i];
        if (defenders[i].health>0 && (order.enemy || order.attack.phase<1 || defenders[i].hitCooldown>0))
            return true;
    }
    for (const auto& foe:skeleton.fighters())
        if (foe.health>0 && (foe.raiding || foe.windup>0 || foe.strikeAnimation>0 ||
            foe.shotTime>0 || foe.hitFlash>0)) return true;
    return false;
}

void TileScene::updateVillage(double dt) {
    if (skeleton.remainingPlayerHealth()>0) player->update(dt);
    updateAllies(static_cast<float>(std::clamp(dt,0.0,0.25)));
    skeleton.update(dt,*player,tileModel,defenders);
    if (!finished()) updateBuilders(static_cast<float>(std::clamp(dt,0.0,0.25)));
    updateInteractions(static_cast<float>(std::clamp(dt,0.0,0.25)));
    supplies.update(static_cast<float>(std::max(0.0,dt)),bases,skeleton);
    if (region.active && !finished() && initialBuildings)
        updateRivalConstruction(static_cast<float>(std::max(0.0,dt)));
    upgrades.updateRivals(static_cast<float>(std::max(0.0,dt)));
    tradeClock+=dt;
    for (std::size_t i=0;i<defenders.size();++i)
        if (defenders[i].health<=0) selected.erase(i+1);
    dayCycle.advance(dt);
    tileRenderer.update(dt);
    campArt.update(static_cast<float>(std::clamp(dt,0.0,0.25)));
}

void TileScene::update(double dt) {
    if (reading) {
        if (!storyPaused && memory->update(dt,*tale)) respond(0);
        return;
    }
    if (finished()) {
        if (fallFrame>0) return updateFall(dt);
        endingTime=std::min(storyDuration,endingTime+dt);
        return;
    }
    if (region.active) dt=approachFall(dt);
    const bool down=!skeleton.remainingPlayerHealth();
    keyboard.update();
    if (overview || down) player->handleJoystick(0,0);
    else if (captureScene.empty()) player->handleInput(keyboard);
    else player->handleJoystick(captureInput.x, captureInput.y);

#if GAME_MOBILE
    float joyX, joyY;
    joystick.getDirection(joyX, joyY);
    if (!overview && !down) player->handleJoystick(joyX, joyY);
#endif

    // An order sent from a distant village should not snap the camera home.
    if (player->hasMoveInput()) freeCam=false;
    if (down || player->hasMoveInput() || player->isJumping()) {
        skeleton.cancelTarget();
        heroDestination.reset();
    }
    if (heroDestination) {
        const auto foot = player->getFootPosition();
        const auto next = SkeletonEncounter::movementWaypoint(tileModel,foot,*heroDestination,true);
        if (endOfRoute(foot,next,*heroDestination)) heroDestination.reset();
        else player->moveToward(next,dt);
    } else if (!down) {
        skeleton.assist(*player, &tileModel);
    }
    updateVillage(dt);
    saveClock+=dt;
    if (region.active && (saveClock>=30 || finished())) {
        saveClock=0;
        pendingCheckpoint|=finished();
        saveVillage();
    }
    if (overview || finished() || fallFrame>0) return;

    // Manual panning releases the camera without cancelling any unit orders.
    const bool panning=captureScene.empty() && cameraPan.update(camera,dt,sceneManager.guestPan);
    if (panning || mouse.isDragging() || mouse.isPinching()) {
        freeCam = true;
        panel.following=-1;
    }
    if (player->hasMoveInput()) panel.following=-1;
    if (panel.following>=0) followTrader(panel.following);

    // Only enforce border constraints if we are not in manual Free Cam mode
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);
    if (!freeCam) {
        // Get the player's active screen coordinates
        const auto visual = player->getVisualPosition();
        const float screenX = visual.x * camera.zoom + camera.offsetX;
        const float screenY = visual.y * camera.zoom + camera.offsetY;

        // Define the border boundary thresholds (10% of screen size)
        const float marginX = static_cast<float>(winW) * 0.10f;
        const float marginY = static_cast<float>(winH) * 0.10f;

        // Adjust camera offsets dynamically only when player hits boundaries
        if (screenX < marginX) {
            camera.offsetX += (marginX - screenX);
        } else if (screenX > static_cast<float>(winW) - marginX) {
            camera.offsetX -= (screenX - (static_cast<float>(winW) - marginX));
        }

        if (screenY < marginY) {
            camera.offsetY += (marginY - screenY);
        } else if (screenY > static_cast<float>(winH) - marginY) {
            camera.offsetY -= (screenY - (static_cast<float>(winH) - marginY));
        }
    }
    if (captureScene.empty()) MapViewport{winW,winH}.limitVillage(camera,tileModel);
    if (storyFrame && !storyPaused && sceneManager.chronicle==SceneManager::Following && !down &&
        !panel.active() && !dragStart && !panStart && !mouse.isPinching() && noticeTime<=0) {
        storyClock=std::fmod(storyClock+float(dt),.8f);
        if (!objective().ready) storyDismissed=false;
        else if (!storyDismissed && (!tale || !tale->ended())) followStory(winW,winH);
    }
}

bool TileScene::prepareCapture(std::string_view scene, int fps) {
    gestures={};
    interaction={};
    captureScene = scene;
    if (scene == "camp") {
        if (bases.buildings.empty()) return false;
        captureCenter = houses[0];
        captureCenter.y -= tileModel.getElevationAtWorld(captureCenter.x, captureCenter.y);
        return true;
    }
    if (scene == "jump") {
        if (tileModel.fitsSurface(player->getFootPosition(), false)) return true;
        for (int y = 8; y < 128; y += 4)
            for (int x = 8; x < 128; x += 4) {
                const auto foot = TileModel::tileToWorld(x, y);
                if (tileModel.fitsSurface(foot, false) && player->setFootPosition(foot)) return true;
            }
        return false;
    }
    // Find a genuine bank with enough water for a visible entry and swim.
    Player probe(renderer, &tileModel);
    for (int y = 8; y < 256; y += 2) {
        for (int x = 8; x < 256; x += 2) {
            const auto dry = TileModel::tileToWorld(x, y);
            if (!tileModel.fitsSurface(dry, false) || !tileModel.canOccupy(dry)) continue;
            for (const auto offset : {Point{1,0}, {-1,0}, {0,1}, {0,-1}}) {
                const auto wet = TileModel::tileToWorld(x + offset.x, y + offset.y);
                if (!tileModel.isWaterAt(wet) || !probe.setFootPosition(dry)) continue;
                const float length = std::hypot(wet.x - dry.x, wet.y - dry.y);
                const SDL_FPoint direction{(wet.x - dry.x) / length, (wet.y - dry.y) / length};
                bool entered = false;
                for (int frame = 0; frame < 2 * fps; ++frame) {
                    probe.handleJoystick(direction.x, direction.y);
                    probe.update(1.0 / fps);
                    entered |= probe.isEnteringWater();
                }
                if (entered && probe.isSwimming() && !probe.isEnteringWater() && player->setFootPosition(dry)) {
                    captureDirection = direction;
                    return true;
                }
            }
        }
    }
    return false;
}

SDL_FPoint TileScene::captureFrame(int frame, int totalFrames, int fps) {
    captureInput = {};
    const int actionStart = fps * 2 / 5;
    if (captureScene == "jump" && frame == actionStart) player->jump();
    if (captureScene == "swim" && frame >= actionStart && frame < actionStart + 2 * fps)
        captureInput = captureDirection;
    const double dt = 1.0 / fps;
    update(dt);
    if (captureScene == "jump") {
        captureActionSeen |= player->isJumping();
        captureActionFinished |= captureActionSeen && !player->isJumping();
    } else if (captureScene == "swim") {
        captureActionSeen |= player->isEnteringWater();
        captureActionFinished |= captureActionSeen && player->isSwimming() && !player->isEnteringWater();
    }

    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    const bool camp = captureScene == "camp";
    if (!camp) {
        const auto foot = player->getVisualFootPosition();
        if (frame == 0) captureCenter = captureTarget = foot;
        // Two successive filters damp changes in both position and velocity.
        // The camera glides into motion and settles after the character stops.
        const float blend = 1.0f - static_cast<float>(std::exp(-dt / 0.12));
        captureTarget.x = std::lerp(captureTarget.x, foot.x, blend);
        captureTarget.y = std::lerp(captureTarget.y, foot.y, blend);
        captureCenter.x = std::lerp(captureCenter.x, captureTarget.x, blend);
        captureCenter.y = std::lerp(captureCenter.y, captureTarget.y, blend);
    }
    const float progress = static_cast<float>(frame) / std::max(1, totalFrames - 1);
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    // An integral terrain pixel scale keeps cached ground and decorations
    // aligned even when the cache is regenerated during a camera pan.
    const float zoom = std::min(width - 2, height - 2) / (camp ? 440.0f : 250.0f);
    camera.zoom = std::max(0.5f, std::round(zoom * WaterSurface::worldPixelSize) / WaterSurface::worldPixelSize);
    camera.offsetX = width * 0.5f - captureCenter.x * camera.zoom + (camp ? (eased - 0.5f) * width * 0.12f : 0);
    camera.offsetY = height * 0.49f - captureCenter.y * camera.zoom;
    return camera.snapCaptureOffset();
}

bool TileScene::captureComplete() const {
    return captureScene == "camp" || captureActionFinished;
}

float TileScene::renderVillage(int winW, int winH, size_t* warmIndex) {
    // During loading only visit the next few drawables. This uses exactly
    // the same sheets, levels and poses as the first playable frame.
    const auto deadline=warmIndex ? SDL_GetTicksNS()+5500000 : 0;
    auto& light=tileRenderer.light;
    if (!warmIndex) {
        light.sky=dayCycle.light();
        campArt.syncWind(dayCycle);
        tileRenderer.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);
        campArt.deferHealth();
    }
    struct Drawable {
        float depth;
        const IsoBases::Placement* placement;
        const SkeletonEncounter::Fighter* fighter;
        std::size_t ally = 0;
        const MineRail::CartPose* cart = nullptr;
        int trade=-1, builder=-1;
    };
    std::vector<Drawable> drawables;
    drawables.reserve(builders.size() + bases.buildings.size() + bases.allies.size() + skeleton.fighters().size() + 4);
    std::vector<MineRail::CartPose> carts(rails.size());
    const auto& economy=supplies.economy();
    if (!fallFrame && (panel.trading || panel.placement)) drawTradePaths();
    for (int i=0;i<3;++i) {
        const auto& road=roads[i];
        if (road.path.points.empty()) continue;
        drawables.push_back({road.stall.y,nullptr,nullptr,0,nullptr,2*i});
        if (economy.trade().unlocked(i)) {
            const auto foot=road.at(economy.trade().merchant(i).distance());
            drawables.push_back({foot.y,nullptr,nullptr,0,nullptr,2*i+1});
        }
    }
    for (std::size_t i=0;i<rails.size();++i) {
        const float laid=economy.trackProgress(i);
        if (!warmIndex) rails[i].drawTrack(renderer,camera,laid,true);
        if (laid<1 || !economy.running(i) || economy.traffic().hidden(i)) continue;
        carts[i]=rails[i].pose(economy.cart(i));
        drawables.push_back({carts[i].depth,nullptr,nullptr,0,&carts[i]});
    }
    // Ballast and sleepers never paint over a neighbouring rail.
    if (!warmIndex) {
        for (std::size_t i=0;i<rails.size();++i)
            if (economy.trackProgress(i)>0) rails[i].drawSteel(renderer,camera);
        MineRail::drawSwitches(renderer,switchArt.get(),camera,economy);
    }
    for (const auto& building : bases.buildings) {
        if (building.enemy) continue;
        const auto rank=upgrades.level({VillageUpgrades::Village,buildingSlot(building)});
        if (!warmIndex && ((fallFrame>0 && building.kind==StrategyCampaign::Hall) ||
            upgrades.health({VillageUpgrades::Village,buildingSlot(building)}).first>0)) {
            campArt.drawBuildingShadow(renderer,tileModel,camera,building.kind,false,building.foot,rank,light.sky);
            light.lamp(workerFoot(building.foot),camera.zoom,building.kind);
        }
        drawables.push_back({building.foot.y,&building,nullptr});
    }
    for (std::size_t i = 0; i < bases.allies.size(); ++i) {
        if (defenders[i].health > 0)
            drawables.push_back({defenders[i].position.y,&bases.allies[i],nullptr,i+1});
    }
    for (const auto& fighter : skeleton.fighters()) {
        if (fighter.health<=0) continue;
        if (!warmIndex && fighter.isBuilding()) {
            campArt.drawBuildingShadow(renderer,tileModel,camera,fighter.kind,true,fighter.position,fighter.level,light.sky);
            light.lamp(workerFoot(fighter.position),camera.zoom,fighter.kind);
        }
        drawables.push_back({fighter.position.y,nullptr,&fighter});
    }
    for (std::size_t i=0;i<builders.size();++i)
        drawables.push_back({builders[i].position.y,nullptr,nullptr,0,nullptr,-1,static_cast<int>(i)});
    drawables.push_back({player->getFootPosition().y,nullptr,nullptr});
    std::stable_sort(drawables.begin(),drawables.end(),[](const Drawable& a,const Drawable& b) {
        return a.depth < b.depth;
    });
    // Cast onto the tracks and ground before any actor can cover a shadow.
    if (!warmIndex) {
        using L=VillageLight;
        if (skeleton.remainingPlayerHealth() && !player->isSwimming() && !player->isEnteringWater() && !player->isLeavingWater()) {
            const auto p=player->getVisualFootPosition();
            const auto facing=gestures.figures[0].facing;
            light.figureShadow({p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY},
                               camera.zoom,L::Flower,facing ? facing<0 : player->isFacingLeft(),player->getJumpHeight());
        }
        for (const auto& worker:builders)
            light.figureShadow(workerFoot(worker.position),camera.zoom,L::Builder,worker.left);
        for (std::size_t i=0;i<defenders.size();++i) {
            const auto p=defenders[i].position;
            const auto kind=bases.allies[i].kind;
            if (defenders[i].health<=0 || (!StrategyCampaign::flying(kind) && tileModel.isWaterAt(p))) continue;
            const auto& gesture=gestures.figures[i+1];
            auto ground=workerFoot(p);
            ground.x+=gesture.flight.x*camera.zoom;
            const bool left=gesture.facing ? gesture.facing<0 : allyOrders[i].motion.heading.x<0;
            light.figureShadow(ground,camera.zoom,L::figureFor(kind,false),left,-gesture.flight.y);
        }
        for (const auto& f:skeleton.fighters()) {
            if (f.health<=0 || f.isBuilding() || (!StrategyCampaign::flying(f.kind) && tileModel.isWaterAt(f.position))) continue;
            light.figureShadow(workerFoot(f.position),camera.zoom,f.isGolem() ? L::Brummfels : L::figureFor(f.kind,true),
                               f.heading.x<0);
        }
        for (int i=0;i<3;++i) {
            const auto& road=roads[i];
            if (road.path.points.empty()) continue;
            light.cartShadow(workerFoot(road.stall),camera.zoom,48,55);
            if (economy.trade().unlocked(i)) {
                const auto& trader=economy.trade().merchant(i);
                const auto p=road.at(trader.distance());
                const auto past=road.at(trader.distance()-12),ahead=road.at(trader.distance()+12);
                const bool left=(ahead.x<past.x)!=trader.returning();
                if (!tileModel.isWaterAt(p)) light.figureShadow(workerFoot(p),camera.zoom,L::Trader,left);
            }
        }
        for (const auto& cart:carts)
            if (cart.cell>=0) light.cartShadow({cart.point.x*camera.zoom+camera.offsetX,cart.point.y*camera.zoom+camera.offsetY},
                                               camera.zoom,18,22);
    }
    const auto start=warmIndex ? *warmIndex : 0;
    for (size_t slot=start;slot<drawables.size();++slot) {
        if (warmIndex) {
            if (slot>start && SDL_GetTicksNS()>=deadline) return float(slot)/drawables.size();
            *warmIndex=slot+1;
        }
        const auto& drawable=drawables[slot];
        if (drawable.builder>=0) {
            drawBuilder(drawable.builder);
        } else if (drawable.trade>=0) {
            drawTrade(drawable.trade/2,drawable.trade%2==0);
        } else if (drawable.cart) {
            const auto line=static_cast<std::size_t>(drawable.cart-carts.data());
            drawable.cart->draw(renderer,mineCart.get(renderer,economy.mineLevel(line)),camera);
        } else if (drawable.placement) {
            const auto& placement = *drawable.placement;
            StrategyCampaign::Entity sprite;
            sprite.kind = placement.kind;
            sprite.enemy = placement.enemy;
            const auto p = drawable.ally ? defenders[drawable.ally-1].position : placement.foot;
            const auto visual=drawable.ally ? allyVisualFoot(drawable.ally-1) : projectFoot(p);
            const SDL_FPoint foot{visual.x*camera.zoom+camera.offsetX,visual.y*camera.zoom+camera.offsetY};
            if (drawable.ally) {
                const auto& gesture=gestures.figures[drawable.ally];
                const SDL_FPoint ground{foot.x,foot.y-gesture.flight.y*camera.zoom};
                if (!panel.upgrading && selected.contains(drawable.ally)) drawSelection(ground);
                const auto& ally = defenders[drawable.ally-1];
                const SDL_Color tint = ally.hitCooldown > 0.32f ? SDL_Color{255,171,171,255} : SDL_Color{255,255,255,255};
                sprite.id=static_cast<int>(drawable.ally);
                const auto& order=allyOrders[drawable.ally-1];
                auto motion=order.motion;
                motion.level=ally.level;
                motion.look=VillageRoster::home[drawable.ally-1].look;
                motion.attackSeed=order.attack.count;
                if (motion.clip==StrategySprites::UnitClip::Attack &&
                    (order.attack.victim || StrategyCampaign::flying(sprite.kind))) {
                    const auto& enemy=skeleton.fighters()[order.attack.targetSlot];
                    const auto point=order.attack.target;
                    motion.missed=!order.attack.victim;
                    const auto target=projectFoot(point);
                    const SDL_FPoint projected{target.x*camera.zoom+camera.offsetX,
                                               target.y*camera.zoom+camera.offsetY};
                    const auto box=campArt.spriteBounds(enemy.kind,true,projected,2*camera.zoom,enemy.look);
                    const float height=tileModel.isWaterAt(point)?12*camera.zoom:box.h*0.5f;
                    motion.attackTarget=SDL_FPoint{projected.x,projected.y-height};
                }
                if (gesture.facing && !StrategyCampaign::flying(sprite.kind)) {
                    gestures.drawPerson(renderer,friendArt.get(renderer,ally.level),drawable.ally,foot,camera.zoom);
                } else {
                    if (gesture.facing) motion.clip=StrategySprites::UnitClip::Walk;
                    campArt.draw(renderer,sprite,foot,2*camera.zoom,tint,motion);
                }
                if (ally.health < ally.maxHealth) {
                    const auto box = campArt.spriteBounds(sprite.kind,false,foot,2*camera.zoom,motion.look);
                    const float height=ally.level>1 ? 45.f : 38.f;
                    const float top=StrategyCampaign::flying(sprite.kind) ? box.y :
                        std::max(box.y,foot.y-(tileModel.isWaterAt(p) ? 28.f : height)*camera.zoom);
                    campArt.drawHealth(renderer,{foot.x,top-3*camera.zoom},camera.zoom,ally.health,ally.maxHealth,
                                       StrategySprites::HealthTone::Friendly);
                }
            } else {
                StrategySprites::UnitMotion appearance;
                sprite.id=buildingSlot(placement);
                appearance.level=upgrades.level({VillageUpgrades::Village,sprite.id});
                const auto* defence=upgrades.defence(sprite.id);
                if (fallFrame>0 && finished() && placement.kind==StrategyCampaign::Hall) {
                    // Keep the actual roof and flag of this level. The foundation
                    // occludes the sinking facade as debris crosses its edge.
                    const auto after=fallFrame-DefeatShot::contact;
                    const float fall=DefeatShot::sample(DefeatShot::follow,after);
                    const SDL_Rect clip{0,0,winW,int(std::round(foot.y))};
                    SDL_SetRenderClipRect(renderer,&clip);
                    const SDL_FPoint roof{foot.x,foot.y+fall*fall*42*camera.zoom};
                    campArt.draw(renderer,sprite,roof,2*camera.zoom,{255,Uint8(177+fall*42),Uint8(144+fall*38),255},appearance);
                    SDL_SetRenderClipRect(renderer,nullptr);
                    if (hallImpact) FigureAnimations::drawCell(renderer,hallImpact.get(),std::clamp(int(after/2),0,17),
                        5,160,128,{80,100},foot,camera.zoom,SDL_FLIP_NONE);
                    continue;
                }
                if (defence && !defence->health) appearance.level=0;
                const auto tint=defence && defence->hitFlash>0 ? SDL_Color{255,142,127,255} : SDL_Color{255,255,255,255};
                campArt.draw(renderer,sprite,foot,2*camera.zoom,tint,appearance);
                if (defence && defence->health>0 && defence->health<defence->maxHealth()) {
                    const auto box=campArt.spriteBounds(sprite.kind,false,foot,2*camera.zoom);
                    campArt.drawHealth(renderer,{foot.x,box.y-3*camera.zoom},camera.zoom,
                        defence->health,defence->maxHealth(),StrategySprites::HealthTone::Friendly);
                }
            }
        } else if (drawable.fighter) {
            bool marked=false;
            for (std::size_t i=0;i<allyOrders.size();++i) {
                const auto& target=allyOrders[i].enemy;
                if (selected.contains(i+1) && target && &skeleton.fighters()[*target]==drawable.fighter) marked=true;
            }
            skeleton.renderEnemy(*drawable.fighter,renderer,tileModel,campArt,camera.zoom,camera.offsetX,camera.offsetY,marked);
        } else {
            if (!skeleton.remainingPlayerHealth()) continue;
            if (!panel.upgrading && selected.contains(0) && captureScene.empty()) {
                const auto foot = player->getVisualFootPosition();
                drawSelection({foot.x*camera.zoom+camera.offsetX,foot.y*camera.zoom+camera.offsetY});
            }
            if (gestures.figures[0].facing) {
                const auto p=player->getVisualFootPosition();
                const SDL_FPoint foot{p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
                gestures.drawPerson(renderer,friendArt.get(renderer,skeleton.playerLevel()),0,foot,camera.zoom);
            } else player->render(renderer,camera.zoom,camera.offsetX,camera.offsetY,skeleton.playerLevel());
        }
    }
    gestures.drawProps(renderer,friendArt.get(renderer),camera);
    skeleton.renderTowerShots(renderer,tileModel,camera.zoom,camera.offsetX,camera.offsetY);
    skeleton.renderVineAttacks(renderer,tileModel,campArt,camera.zoom,camera.offsetX,camera.offsetY);
    if (skeleton.remainingPlayerHealth()>0) skeleton.renderPlayerEffects(renderer,*player,campArt,camera.zoom,camera.offsetX,camera.offsetY);
    if (!warmIndex) {
        light.finish();
        if (light.sky.night>0) for (const auto& worker:builders) {
            if (const auto aim=worker.lampTarget(upgrades,tileModel))
                light.headlamp(worker,workerFoot(worker.position),workerFoot(*aim),camera.zoom);
        }
        if (fallFrame>0 || reading) {
            campArt.discardHealth();
            return 1.f;
        }
        campArt.flushHealth(renderer);
        if (panel.upgrading) drawUpgradeMarker();
        if (!panel.upgrading && captureScene.empty()) drawUnitMarkers();
    }
    return 1.f;
}

void TileScene::render(const double fps) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);
    if (fallFrame>0) return renderFall(winW,winH);
    if (finished()) return renderEnding(winW,winH);
    if (overview) return renderOverview(winW,winH,fps);
    if (reading) return drawStory(winW,winH);
    renderVillage(winW,winH);
#if GAME_MOBILE
    joystick.updateLayout(static_cast<float>(winW), static_cast<float>(winH));
    if (!panel.active()) joystick.render(renderer);
#endif
    if (captureScene.empty()) {
        if (dragStart && draggingSelection) {
            const SDL_FRect area{std::min(dragStart->x,pointer.x),std::min(dragStart->y,pointer.y),
                                 std::abs(dragStart->x-pointer.x),std::abs(dragStart->y-pointer.y)};
            SDL_SetRenderDrawColor(renderer,126,255,194,255);
            SDL_RenderRect(renderer,&area);
        }
        if (panel.placement && pointer.x>=0 && pointer.y>=0) {
            panel.touchPreview=false;
            if (VillagePanel::layout(winW,winH).overControls(pointer)) proposal.reset();
            else survey(pointer);
        }
        const auto notice=buildNotice();
        if (panel.placement) drawSurvey(notice);
        drawBuildingHover(winW,winH);
        if (!panel.active()) drawBuilderTools(winW,winH);
        ui.render(fps,std::max(550,winW-115));
        if (!bases.buildings.empty())
            panel.render(renderer,campArt,supplies,actionIcons.get(),selected.size(),winW,winH,notice,&traders,pointer);
        if (region.active && !panel.upgrading) renderWarning(winW,winH);
        if (storyFrame) drawStory(winW,winH);
        if (panel.upgrading) {
            const auto t=*panel.upgrading;
            UpgradeMenu(winW,winH,upgrades.count(t.tab)).draw(renderer,upgrades,t,supplies.economy(),
                campArt,friendArt,traders,mineCart);
        }
    }
}
