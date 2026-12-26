#include "strategy_scene.h"
#include "game/i18n/language.h"
#include "map_camera.h"

namespace {
using Campaign = StrategyCampaign;
constexpr SDL_Color paper{244,231,193,255}, gold{245,185,85,255};
constexpr SDL_Color ink{19,27,40,244}, friendly{82,199,179,255}, hostile{222,103,98,255};
constexpr const char* names[]{"RATHAUS","KASERNE","MINE","TURM","LAGER","ARBEITER",
                              "KLINGE","SCHILD","FUNKEN","WACHE","SCHUETZE","DUNKLER MARSCHALL","KUNDSCHAFTER","ELEKTROBIENE","DAMPFLIBELLE"};

bool contains(SDL_FRect r,float x,float y) {
    return x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h;
}
}

StrategyScene::StrategyScene(SDL_Renderer* r)
    : renderer(r),ground(r,terrain,Campaign::size),spriteAtlas(r),heroAnimation(r),text(2,paper,1,r) {
    SDL_GetRenderOutputSize(renderer,&width,&height);
    if (char* path=SDL_GetPrefPath("Jochengehtab","FarmingGame")) {
        savePath=std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path)))/"campaign-v1.sav";
        checkpoint=savePath;
        checkpoint+=".siege";
        SDL_free(path);
    }
    if (!game.load(savePath)) {
        game.reset();
        selection={Campaign::heroId};
    }
    if (game.resolve(std::time(nullptr))) save();
    camera.zoom=0.85f;
    center({24,24});
}

StrategyScene::~StrategyScene() { save(); }

void StrategyScene::save() {
    if (!game.save(savePath)) game.notice=i18n::tr("SPIELSTAND KONNTE NICHT GESPEICHERT WERDEN");
}

void StrategyScene::center(Point tile) {
    const auto p=TileModel::tileToWorld(tile.x,tile.y);
    camera.offsetX=width*0.5f-p.x*camera.zoom;
    camera.offsetY=height*0.48f-p.y*camera.zoom;
}

SDL_FPoint StrategyScene::project(float x,float y) {
    auto p=TileModel::tileToWorld(x,y);
    p.y-=terrain.getElevationAtWorld(p.x,p.y);
    return {p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
}

Point StrategyScene::unproject(float x,float y) {
    const float worldX=(x-camera.offsetX)/camera.zoom;
    const float worldY=(y-camera.offsetY)/camera.zoom;
    const auto groundPoint=terrain.groundAtProjection({worldX,worldY});
    const auto p=TileModel::worldToTile(groundPoint.x,groundPoint.y);
    return {std::clamp(static_cast<int>(std::round(p.x)),1,Campaign::size-2),
            std::clamp(static_cast<int>(std::round(p.y)),1,Campaign::size-2)};
}

void StrategyScene::panel() {
    buttons.clear();
    float x=9,y=height-39;
    auto add=[&](int action,std::string label,bool active=false) {
        const float w=std::max(54,text.measureTextWidth(label)+18);
        if (x+w>width-5 && x>9) { x=9; y-=34; }
        buttons.push_back({{x,y,w,29},std::move(label),action,active});
        x+=w+5;
    };
    add(Map,mapOpen?i18n::tr("SCHLACHT"):i18n::tr("KARTE"),mapOpen);
    add(Home,i18n::tr("HEIMAT"));
    if (mapOpen) {
        add(FocusRegion,i18n::tr("ZUM GEBIET"));
        add(Dispatch,i18n::tr("EXPEDITION"));
        return;
    }
    add(Group,i18n::tr("GRUPPE"),groupMode);
    add(Skill,i18n::tr("FAEHIGKEIT"),targetingSkill);
    const auto* first=selection.empty()? nullptr : game.find(selection.front());
    const bool worker=std::any_of(selection.begin(),selection.end(),[&](int id){
        const auto* e=game.find(id); return e && e->kind==Campaign::Worker;
    });
    if (worker) {
        add(BuildMine,i18n::tr("MINE 25"),placement==Campaign::Mine);
        add(BuildTower,i18n::tr("TURM 45"),placement==Campaign::Tower);
        add(BuildDepot,i18n::tr("LAGER 20"),placement==Campaign::Depot);
        add(BuildWorkshop,i18n::tr("KASERNE 40"),placement==Campaign::Workshop);
    } else if (first && first->kind==Campaign::Hall) {
        add(NewWorker,i18n::tr("ARBEITER 15"));
        if (!game.find(Campaign::heroId)) add(RecallHero,i18n::tr("HELD 30"));
        add(Upgrade,i18n::tr("AUSBAU ")+std::to_string(game.tier*60));
    } else if (first && first->kind==Campaign::Workshop) {
        add(NewBlade,i18n::tr("KLINGE 30"));
        add(NewShield,i18n::tr("SCHILD 30"));
        add(NewSpark,i18n::tr("FUNKEN 30"));
        add(NewScout,i18n::tr("KUNDSCHAFTER 30"));
        add(NewBee,i18n::tr("BIENE 30"));
        add(NewDragonfly,i18n::tr("LIBELLE 30"));
    } else if (first && first->kind==Campaign::Tower) {
        add(SlowTower,i18n::tr("BREMSEN 25"));
        add(HeavyTower,i18n::tr("WUCHT 25"));
    }
    add(Save,i18n::tr("SPEICHERN"));
    if (game.find(Campaign::heroId) && !game.reserved(Campaign::heroId))
        add(100+Campaign::heroId,i18n::tr("HAUPTHELD"),!selection.empty() && selection.front()==Campaign::heroId);
    std::array<bool,Campaign::Dragonfly+1> shown{};
    for (const auto& e:game.entities) {
        if (e.enemy || e.id==Campaign::heroId || !Campaign::fighter(e.kind) || game.reserved(e.id) || shown[e.kind]) continue;
        shown[e.kind]=true;
        add(100+e.id,i18n::tr(names[e.kind]),!selection.empty() && selection.front()==e.id);
    }
}

void StrategyScene::command(int action) {
    switch (action) {
        case Map: mapOpen=!mapOpen; placement.reset(); break;
        case Home: mapOpen=false; center({24,24}); selection={1}; placement.reset(); break;
        case Group: groupMode=!groupMode; placement.reset(); break;
        case Skill: targetingSkill=!targetingSkill; placement.reset(); break;
        case Save: game.notice=i18n::tr("SPIELSTAND GESPEICHERT"); save(); break;
        case BuildMine: placement=Campaign::Mine; break;
        case BuildTower: placement=Campaign::Tower; break;
        case BuildDepot: placement=Campaign::Depot; break;
        case BuildWorkshop: placement=Campaign::Workshop; break;
        case NewWorker: if (game.recruit(Campaign::Worker)) save(); break;
        case RecallHero: if (game.recruit(Campaign::Blade,true)) { selection={Campaign::heroId}; save(); } break;
        case NewBlade: if (game.recruit(Campaign::Blade)) save(); break;
        case NewShield: if (game.recruit(Campaign::Shield)) save(); break;
        case NewSpark: if (game.recruit(Campaign::Spark)) save(); break;
        case NewScout: if (game.recruit(Campaign::Scout)) save(); break;
        case NewBee: if (game.recruit(Campaign::Bee)) save(); break;
        case NewDragonfly: if (game.recruit(Campaign::Dragonfly)) save(); break;
        case Upgrade: if (game.research()) save(); break;
        case SlowTower: if (!selection.empty() && game.specialize(selection.front(),1)) save(); break;
        case HeavyTower: if (!selection.empty() && game.specialize(selection.front(),2)) save(); break;
        case FocusRegion: center(game.regions[selectedRegion].center); mapOpen=false; break;
        case Dispatch: if (game.launch(selectedRegion,selection,std::time(nullptr))) save(); break;
        default:
            if (action>=100 && !game.reserved(action-100)) {
                if (const auto* e=game.find(action-100)) {
                    mapOpen=false;
                    placement.reset();
                    selection={e->id};
                    center(Campaign::tile(*e));
                }
            }
            break;
    }
}

void StrategyScene::click(float x,float y,bool forceOrder) {
    for (const auto& b:buttons) if (!forceOrder && contains(b.rect,x,y)) { command(b.command); return; }
    if (mapOpen) {
        for (int region=0;region<5;++region) {
            if (!contains(regionCard(region),x,y)) continue;
            selectedRegion=region;
            break;
        }
        return;
    }
    const auto tile=unproject(x,y);
    if (placement) {
        if (game.construct(*placement,tile,selection)) { placement.reset(); save(); }
        return;
    }
    if (targetingSkill) {
        const auto* hero=game.find(Campaign::heroId);
        const float previousSkill=hero ? hero->skill : 0.0f;
        game.ability(selection,tile);
        if (hero && hero->skill>previousSkill) heroAnimation.playAttack(true,hero->spriteHeading);
        targetingSkill=false;
        return;
    }
    int target=0;
    bool enemy=false;
    float best=std::numeric_limits<float>::infinity();
    for (const auto& e:game.entities) {
        if (e.hp<=0 || game.reserved(e.id) || !game.isKnown(e)) continue;
        const auto p=project(e.x,e.y);
        auto box=e.id==Campaign::heroId
            ? CharacterAnimation::heroBounds(p,camera.zoom)
            : spriteAtlas.spriteBounds(e.kind,e.enemy,p,2*camera.zoom);
        const float padding=std::max(3.0f,5*camera.zoom);
        box={box.x-padding,box.y-padding,box.w+2*padding,box.h+2*padding};
        if (!contains(box,x,y)) continue;
        const float gap=std::hypot(x-p.x,y-(box.y+box.h/2));
        if (gap<best) { best=gap; target=e.id; enemy=e.enemy; }
    }
    if (!forceOrder && target && !enemy) {
        const auto* e=game.find(target);
        const auto* first=selection.empty()? nullptr : game.find(selection.front());
        if (first && first->kind==Campaign::Worker && Campaign::structure(e->kind) && first->id!=target
            && (e->kind==Campaign::Mine || e->progress<100 || e->hp<Campaign::maxHealth(e->kind))) {
            game.order(selection,tile,target);
            return;
        }
        selection={target};
        return;
    }
    game.order(selection,tile,target);
}

void StrategyScene::selectGroup(SDL_FPoint a,SDL_FPoint b) {
    selection.clear();
    const SDL_FRect box{std::min(a.x,b.x),std::min(a.y,b.y),std::abs(a.x-b.x),std::abs(a.y-b.y)};
    for (const auto& e:game.entities) {
        if (e.hp<=0 || e.enemy || Campaign::structure(e.kind) || game.reserved(e.id)) continue;
        const auto p=project(e.x,e.y);
        if (contains(box,p.x,p.y-12*camera.zoom)) selection.push_back(e.id);
    }
}

void StrategyScene::handleEvent(SDL_Event& event) {
    cameraPan.handleEvent(event);
    SDL_GetRenderOutputSize(renderer,&width,&height);
    const MapViewport view{width,height};
    panel();
    if ((event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_UP)
        && event.button.which==SDL_TOUCH_MOUSEID) return;
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.repeat) break;
            switch (event.key.scancode) {
                case SDL_SCANCODE_M: command(Map); break;
                case SDL_SCANCODE_H: command(Home); break;
                case SDL_SCANCODE_1: command(100+Campaign::heroId); break;
                case SDL_SCANCODE_F: command(Skill); break;
                case SDL_SCANCODE_F5: command(Save); break;
                default: break;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (!mapOpen) mouse.calculateZoom(event,view.villageMinimum());
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event.button.button==SDL_BUTTON_LEFT) dragStart=pointer=SDL_FPoint{event.button.x,event.button.y};
            break;
        case SDL_EVENT_MOUSE_MOTION:
            pointer={event.motion.x,event.motion.y};
            if (!mapOpen && event.motion.state & SDL_BUTTON_MMASK) {
                camera.offsetX+=event.motion.xrel;
                camera.offsetY+=event.motion.yrel;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button==SDL_BUTTON_RIGHT) click(event.button.x,event.button.y,true);
            if (event.button.button==SDL_BUTTON_LEFT && dragStart) {
                const SDL_FPoint end{event.button.x,event.button.y};
                if (!mapOpen && !placement && !targetingSkill && std::hypot(end.x-dragStart->x,end.y-dragStart->y)>8)
                    selectGroup(*dragStart,end);
                else click(end.x,end.y,false);
                dragStart.reset();
            }
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            const SDL_FPoint pos{event.tfinger.x*width,event.tfinger.y*height};
            const auto id=event.tfinger.fingerID;
            const bool overButton=std::any_of(buttons.begin(),buttons.end(),[&](const auto& b){return contains(b.rect,pos.x,pos.y);});
            if (groupMode && !mapOpen && !groupFinger && event.type==SDL_EVENT_FINGER_DOWN && !overButton) {
                groupFinger=id;
                dragStart=pointer=pos;
            } else if (groupFinger==id) {
                pointer=pos;
                if (event.type==SDL_EVENT_FINGER_UP || event.type==SDL_EVENT_FINGER_CANCELED) {
                    if (event.type==SDL_EVENT_FINGER_UP && dragStart) {
                        if (std::hypot(pos.x-dragStart->x,pos.y-dragStart->y)>8) selectGroup(*dragStart,pos);
                        else click(pos.x,pos.y,false);
                    }
                    groupMode=false;
                    groupFinger.reset();
                    dragStart.reset();
                }
            } else if (const auto tap=mouse.handleTouch(event,width,height,view.villageMinimum()))
                click(tap->screenX,tap->screenY,false);
            break;
        }
        default: break;
    }
    if (!mapOpen) view.limitVillage(camera,terrain,Campaign::size);
}

void StrategyScene::update(double dt) {
    if (!mapOpen) {
        cameraPan.update(camera,dt);
        MapViewport{width,height}.limitVillage(camera,terrain,Campaign::size);
    }
    const float elapsed=static_cast<float>(std::clamp(dt,0.0,0.25));
    tickRemainder+=elapsed;
    dayCycle.advance(elapsed);
    ground.update(elapsed);
    spriteAtlas.update(elapsed);
    while (tickRemainder>=0.1f) {
        tickRemainder-=0.1f;
        if (game.impendingRaid(0.1f)) {
            game.save(checkpoint);
        }
        const auto* hero=game.find(Campaign::heroId);
        const auto before=hero ? TileModel::tileToWorld(hero->x,hero->y) : SDL_FPoint{};
        if (!game.tick(0.1f)) {
            if (!game.load(checkpoint) && !game.load(savePath)) { game=Campaign{}; game.reset(); }
            game.resumeAfterDefeat();
            selection={1};
            center({24,24});
            save();
            break;
        }
        if (const auto* current=game.find(Campaign::heroId)) {
            const auto after=TileModel::tileToWorld(current->x,current->y);
            const SDL_FPoint moved{after.x-before.x,after.y-before.y};
            const float distance=std::hypot(moved.x,moved.y);
            heroSpeed=distance/0.1f;
            heroAnimation.setSwimming(Campaign::swimming(*current),distance>0.0f || heroAnimation.isWaterTransitioning());
            heroAnimation.update(0.1f,moved.x,moved.y,distance);
            if (current->spriteAttack==Campaign::attackAnimationTime)
                heroAnimation.playAttack(false,current->spriteHeading,Campaign::attackAnimationTime);
        }
    }
    if (game.resolve(std::time(nullptr))) save();
    autosave+=elapsed;
    if (autosave>=3.0f) { autosave=0; save(); }
    std::erase_if(selection,[&](int id){return !game.find(id) || game.reserved(id);});
}

void StrategyScene::rect(float x,float y,float w,float h,SDL_Color color) {
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
    const SDL_FRect box{x,y,w,h};
    SDL_RenderFillRect(renderer,&box);
}

void StrategyScene::drawUnit(const Campaign::Entity& e,SDL_FPoint p) {
    const float s=camera.zoom;
    const bool selected=std::find(selection.begin(),selection.end(),e.id)!=selection.end();
    const bool building=Campaign::structure(e.kind);
    const bool mainHero=e.id==Campaign::heroId;
    const bool swimming=Campaign::swimming(e);
    const auto bounds=mainHero ? CharacterAnimation::heroBounds(p,s)
                               : spriteAtlas.spriteBounds(e.kind,e.enemy,p,2*s);
    const float shadow=building ? bounds.w*0.86f : (e.kind==Campaign::DarkMarshal ? 34 : 20)*s;
    if (selected) rect(p.x-shadow/2,p.y-2*s,shadow,5*s,gold);
    const auto attackPoint=[&]() {
        const auto* enemy=game.find(e.spriteTargetId);
        auto target=enemy?project(enemy->x,enemy->y):project(e.spriteTarget.x,e.spriteTarget.y);
        const float height=enemy? (Campaign::swimming(*enemy) ? 12*s :
            enemy->id==Campaign::heroId ? CharacterAnimation::torsoHeight*s :
            spriteAtlas.spriteBounds(enemy->kind,enemy->enemy,target,2*s).h*0.5f):25*s;
        return std::pair{target,height};
    };
    if (mainHero) {
        heroAnimation.render(renderer,std::round(p.x-32*s),std::round(p.y-58*s),2*s,
                             tickRemainder,heroSpeed*tickRemainder,1,false);
        if (e.spriteAttack>tickRemainder) {
            const auto [target,height]=attackPoint();
            heroAnimation.renderImpact(renderer,p,target,height/s,s,tickRemainder);
        }
    } else {
        using StrategySprites::UnitClip;
        StrategySprites::UnitMotion motion{e.spriteHeading};
        const float skillAge=Campaign::abilityCooldown-e.skill+tickRemainder;
        if (swimming)
            motion={e.spriteHeading,e.spriteMoving ? UnitClip::Swim : UnitClip::SwimIdle,
                    std::fmod(e.spriteWalk+tickRemainder*e.spriteWalkRate,1.0f)};
        else if (!e.enemy && Campaign::fighter(e.kind) && skillAge<SpriteSequence::spinDuration)
            motion={e.spriteHeading,UnitClip::Spin,skillAge/SpriteSequence::spinDuration};
        else if (e.spriteAttack>tickRemainder)
            motion={e.spriteHeading,UnitClip::Attack,1.0f-(e.spriteAttack-tickRemainder)/(e.kind==Campaign::DarkMarshal ? Campaign::vineDuration : Campaign::attackDuration(e.kind))};
        else if (e.spriteMoving)
            motion={e.spriteHeading,UnitClip::Walk,std::fmod(e.spriteWalk+tickRemainder*e.spriteWalkRate,1.0f)};
        motion.attackVariant=e.spriteAttackVariant;
        motion.attackSeed=e.spriteAttackCount;
        if (motion.clip==UnitClip::Attack) {
            const auto [target,height]=attackPoint();
            motion.attackTarget=SDL_FPoint{target.x,target.y-height};
        }
        spriteAtlas.draw(renderer,e,p,2*s,{255,255,255,255},motion);
    }

    if (building) {
        if (e.progress<100) {
            const float top=bounds.y-std::max(20.f,18*s);
            rect(bounds.x,top,bounds.w,4*s,ink);
            rect(bounds.x,top,bounds.w*e.progress/100,4*s,gold);
        }
        if (e.upgrade) rect(p.x+7*s,p.y-18*s,4*s,4*s,e.upgrade==1?friendly:gold);
        if (s>=0.58f) text.drawText(bounds.x,p.y+10*s,i18n::tr(names[e.kind]),true,ink,3);
    } else {
        if (e.cargo) rect(p.x-11*s,p.y-18*s,5*s,6*s,gold);
    }
    if (e.kind==Campaign::DarkMarshal && s>=0.58f)
        text.drawText(bounds.x,p.y+10*s,i18n::tr(names[e.kind]),true,ink,3);
    using StrategySprites::HealthTone;
    const auto tone=mainHero ? HealthTone::Gold : e.enemy ? HealthTone::Hostile : HealthTone::Friendly;
    spriteAtlas.drawHealth(renderer,{p.x,bounds.y-3*s},s,e.hp,Campaign::maxHealth(e.kind),tone);
}

SDL_FRect StrategyScene::regionCard(int region) const {
    constexpr std::array<Point,5> layout{{{0,0},{0,-1},{1,0},{0,1},{-1,0}}};
    const float cellWidth=std::min(182.0f,(width-32.0f)/3), cellHeight=59.0f;
    const float centerX=width*0.5f, centerY=std::clamp(height*0.50f,170.0f,390.0f);
    return {centerX+layout[region].x*(cellWidth+5)-cellWidth/2,
            centerY+layout[region].y*(cellHeight+9)-cellHeight/2,cellWidth,cellHeight};
}

void StrategyScene::drawMap() {
    rect(0,0,width,height,{20,32,42,255});
    text.drawText(16,91,i18n::tr("FRONTKARTE   GEBIET AUSWAEHLEN"),false);
    const auto home=regionCard(0);
    rect(home.x-75,home.y+home.h/2-2,home.w+150,4,{72,100,100,255});
    rect(home.x+home.w/2-2,home.y-55,4,home.h+110,{72,100,100,255});
    for (int i=0;i<5;++i) {
        const auto& r=game.regions[i];
        const auto card=regionCard(i);
        const auto color=r.control==Campaign::Owned?friendly:r.control==Campaign::Contested?gold:hostile;
        rect(card.x,card.y,card.w,card.h,i==selectedRegion?SDL_Color{61,76,85,255}:ink);
        rect(card.x,card.y,card.w,3,color);
        text.drawText(card.x+7,card.y+11,i18n::tr(r.name),false);
        text.setScale(1);
        text.drawText(card.x+7,card.y+29,r.control==Campaign::Owned?i18n::tr("GESICHERT"):r.control==Campaign::Contested?
                      i18n::tr("UMKAEMPFT"):r.explored?i18n::tr("FEINDLICH"):i18n::tr("UNERKUNDET"),false);
        if (r.defense>0) text.drawText(card.x+7,card.y+43,i18n::format("{0} S HALTEN",{std::to_string(static_cast<int>(std::ceil(r.defense)))}),false);
        text.setScale(2);
    }
    std::string info=i18n::tr("EXPEDITION  STUFE 3  3 SIEGE  60 ERZ");
    if (game.expedition.finish) {
        info=std::string(i18n::tr("UNTERWEGS   "))+i18n::tr(game.regions[game.expedition.region].name)
            +"   "+std::to_string(std::max<std::time_t>(0,game.expedition.finish-std::time(nullptr)))+i18n::tr(" S");
    } else if (selectedRegion && game.tier==3 && game.victories>=3) {
        const auto* unit=game.expeditionFighter(selection);
        info=i18n::tr("ERFOLGSCHANCE ")+std::to_string(game.expeditionChance(selectedRegion,unit))+i18n::tr(" PROZENT  20 MIN");
    }
    text.drawText(16,height-70,info,false);
}

void StrategyScene::render(double) {
    SDL_GetRenderOutputSize(renderer,&width,&height);
    if (mapOpen) drawMap();
    else {
        ground.light.sky=dayCycle.light();
        spriteAtlas.syncWind(dayCycle);
        ground.render(camera.zoom,camera.offsetX,camera.offsetY,width,height);
        for (int i=0;i<5;++i) {
            if (!game.regions[i].explored) continue;
            const auto deposit=Campaign::deposits[i];
            const auto p=project(deposit.x,deposit.y);
            const float s=camera.zoom;
            rect(p.x-10*s,p.y-5*s,20*s,10*s,ink);
            rect(p.x-7*s,p.y-9*s,6*s,10*s,gold);
            rect(p.x+2*s,p.y-11*s,5*s,13*s,{161,127,77,255});
        }
        std::vector<const Campaign::Entity*> visible;
        for (const auto& e:game.entities) {
            if (e.hp<=0 || game.reserved(e.id) || !game.isKnown(e)) continue;
            const auto p=project(e.x,e.y);
            if (p.x>=-100 && p.x<=width+100 && p.y>=-50 && p.y<=height+145) visible.push_back(&e);
        }
        std::stable_sort(visible.begin(),visible.end(),[](auto* a,auto* b){return a->x+a->y<b->x+b->y;});
        for (auto* e:visible) {
            const auto foot=project(e->x,e->y);
            if (Campaign::structure(e->kind)) {
                spriteAtlas.drawBuildingShadow(renderer,terrain,camera,e->kind,e->enemy,
                                              TileModel::tileToWorld(e->x,e->y),1,ground.light.sky);
                ground.light.lamp(foot,camera.zoom,e->kind);
            } else if (!Campaign::swimming(*e)) {
                const auto figure=e->id==Campaign::heroId ? VillageLight::Flower : VillageLight::figureFor(e->kind,e->enemy);
                ground.light.figureShadow(foot,camera.zoom,figure,e->spriteHeading.x<0);
            }
        }
        spriteAtlas.deferHealth();
        for (auto* e:visible) drawUnit(*e,project(e->x,e->y));
        for (const auto& vine:game.vines) {
            const auto* caster=game.find(vine.caster);
            if (caster && game.isKnown(*caster))
                spriteAtlas.drawVines(renderer,project(vine.x,vine.y),camera.zoom,
                                      1.0f-(vine.remaining-tickRemainder)/Campaign::vineDuration);
        }
        for (const auto& shot:game.shots) {
            const auto a=project(shot.x,shot.y), b=project(shot.targetX,shot.targetY);
            const float t=1.0f-shot.remaining/0.27f;
            rect(std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)-17*camera.zoom,6*camera.zoom,3*camera.zoom,gold);
        }
        ground.light.finish();
        spriteAtlas.flushHealth(renderer);
        if (dragStart && !placement && std::hypot(pointer.x-dragStart->x,pointer.y-dragStart->y)>8) {
            SDL_SetRenderDrawColor(renderer,friendly.r,friendly.g,friendly.b,255);
            const SDL_FRect box{std::min(pointer.x,dragStart->x),std::min(pointer.y,dragStart->y),
                                std::abs(pointer.x-dragStart->x),std::abs(pointer.y-dragStart->y)};
            SDL_RenderRect(renderer,&box);
        }
    }

    rect(0,0,width,59,ink);
    text.setColor(gold);
    text.drawText(13,10,i18n::tr("GRENZLANDE"),false);
    text.setColor(paper);
    text.drawText(13,29,i18n::tr("ERZ ")+std::to_string(game.ore)+i18n::tr("   RATHAUS ")+std::to_string(game.tier)
                  +i18n::tr("   SIEGE ")+std::to_string(game.victories),false);
    const auto* first=selection.empty()?nullptr:game.find(selection.front());
    if (!mapOpen && first && width>=460)
        text.drawText(width*0.56f,29,std::string(first->id==Campaign::heroId ? i18n::tr("HAUPTHELD") : i18n::tr(names[first->kind]))+"   I "+std::to_string(selection.size()),false);
    text.drawText(13,62,placement?i18n::tr("BAUPLATZ ANTIPPEN"):targetingSkill?i18n::tr("ZIEL FUER FAEHIGKEIT WAHLEN"):game.notice,true,ink,4);
    panel();
    for (const auto& button:buttons) {
        rect(button.rect.x,button.rect.y,button.rect.w,button.rect.h,button.active?SDL_Color{62,111,101,255}:ink);
        rect(button.rect.x,button.rect.y,button.rect.w,2,button.active?gold:friendly);
        text.drawText(button.rect.x+9,button.rect.y+11,button.label,false);
    }
}
