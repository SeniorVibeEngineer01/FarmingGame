#include "tile_scene.h"
#include "game/i18n/language.h"
#include "map_camera.h"
#include "scene_factory.h"
#include "game/view/defeat_shot.h"
#include "game/view/sunrise.h"
#include <chrono>

namespace {
constexpr SDL_Color ink{22,28,47,235}, paper{255,242,208,255}, gold{255,202,100,255}, mint{132,246,193,255};
constexpr std::array names{"HEIMAT","MARSCHALL","BRUMMFELS"};

void centered(Text& text,float x,float y,const std::string& line) {
    text.drawText(std::round(x-text.measureTextWidth(line)*.5f),y,line,true,ink,6);
}

std::string status(const SkeletonEncounter& battle) {
    const auto seconds=[](float time) { return std::to_string(int(std::ceil(time)))+i18n::tr(" S"); };
    if (battle.downTime()>0) return i18n::format("HELD KEHRT IN {0} ZURUECK",{seconds(battle.downTime())});
    if (const int count=battle.raiders()) return i18n::format("ANGRIFF   /   {0} FEINDE UNTERWEGS",{std::to_string(count)});
    if (const int base=battle.approaching()) return i18n::format("{0} GREIFT IN {1} AN",{i18n::tr(names[base]),seconds(battle.nextRaid())});
    return i18n::tr("KEIN ANGRIFF IN SICHT");
}
}

void TileScene::returnToWorld() {
    if (!sceneManager.returnToPreviousAfterEvent())
        sceneManager.replaceAfterEvent(makeWorldScene(renderer,sceneManager));
}

void TileScene::showOverview() {
    if (overview || finished() || bases.buildings.empty()) return;
    villageCamera=camera;
    overview=true;
    hovered.reset();
    panel.close();
    panel.following=-1;
    proposal.reset();
    dragStart.reset();
    panStart.reset();
    draggingSelection=false;
}

void TileScene::leaveOverview() {
    camera=villageCamera;
    overview=false;
}

void TileScene::handleOverview(SDL_Event& event,int w,int h) {
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) saveVillage();
    if (mapUI.handleEvent(event,w,h)) return;
    if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        event.key.scancode==SDL_SCANCODE_ESCAPE)
        return leaveOverview();
    SDL_FPoint point;
    if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT)
        point={event.button.x,event.button.y};
    else if (event.type==SDL_EVENT_FINGER_UP) point={event.tfinger.x*w,event.tfinger.y*h};
    else return;
    const auto focus=camera.screenToWorld(int(point.x),int(point.y));
    leaveOverview();
    camera.zoom=std::max(1.f,camera.zoom);
    camera.offsetX=w*.5f-focus.x*camera.zoom;
    camera.offsetY=h*.5f-focus.y*camera.zoom;
    MapViewport{w,h}.limitVillage(camera,tileModel);
    freeCam=true;
}

void TileScene::fitOverview(int w,int h) {
    auto lo=projectFoot(houses[0]),hi=lo;
    const auto include=[&](SDL_FPoint foot) {
        const auto p=projectFoot(foot);
        lo.x=std::min(lo.x,p.x); hi.x=std::max(hi.x,p.x);
        lo.y=std::min(lo.y,p.y); hi.y=std::max(hi.y,p.y);
    };
    for (const auto& site:bases.buildings) include(site.foot);
    for (const auto& f:skeleton.fighters()) if (f.health>0) include(f.position);
    for (const auto& a:defenders) if (a.health>0) include(a.position);
    include(player->getFootPosition());
    camera.zoom=std::clamp(std::min((w-88)/(hi.x-lo.x+128),(h-174)/(hi.y-lo.y+96)),.15f,.95f);
    camera.offsetX=(w-(lo.x+hi.x)*camera.zoom)*.5f;
    camera.offsetY=(h-(lo.y+hi.y)*camera.zoom)*.5f+6;
}

void TileScene::drawOverviewPins(int w,int h) {
    const float size=w>=850 && h>=480 ? 2.f : 1.f;
    const auto pin=[&](int icon,SDL_FPoint foot,float scale) {
        auto p=projectFoot(foot);
        p={p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
        FigureAnimations::drawCell(renderer,pins.get(),icon,7,12,12,{6,6},p,scale,SDL_FLIP_NONE);
        return p;
    };
    std::array<int,3> health{upgrades.health({VillageUpgrades::Village,StrategyCampaign::Hall}).first,0,0};
    for (const auto& a:defenders) if (a.health>0) pin(3,a.position,size);
    if (skeleton.remainingPlayerHealth()) pin(3,player->getFootPosition(),size+1);
    for (const auto& f:skeleton.fighters()) {
        if (f.kind==StrategyCampaign::Hall) health[f.base]=f.health;
        if (!f.isBuilding() && f.health>0 && !f.raiding) pin(skeleton.allied(f.base)?3:4,f.position,size);
    }
    for (int base=0;base<3;++base) {
        const bool friendly=base==0 || skeleton.allied(base);
        const auto p=pin(health[base]?(friendly?0:base):6,houses[base],size+1);
        Text label(int(size),friendly?mint:paper,1,renderer);
        centered(label,p.x,p.y-17-12*size,std::string(i18n::tr(names[base]))+"  "+
            (health[base]?std::to_string(health[base])+i18n::tr(" LP"):i18n::tr("GEFALLEN")));
    }
    for (const auto& f:skeleton.fighters()) if (f.raiding && f.health>0) pin(5,f.position,size+1);
}

void TileScene::renderOverview(int w,int h,double fps) {
    fitOverview(w,h);
    renderVillage(w,h);
    drawOverviewPins(w,h);

    const auto row=[&](float y,const std::string& value,SDL_Color color,float width) {
        Text title(2,color,1,renderer);
        title.fitLabel(value,width,15,2);
        title.drawText(18,y,value,true,ink,6);
    };
    row(16,i18n::tr("GEBIET ")+std::to_string(region.x/PIXEL_SIZE)+" / "+std::to_string(region.y/PIXEL_SIZE)+
           "    "+status(skeleton),gold,std::min(w-36,std::max(510,w-150)));
    row(43,i18n::tr("GRUEN  VERBUENDETE     ROT  FEINDE     GOLD  ANGREIFER"),paper,w-36);
    row(h-29,i18n::tr("ORT ANKLICKEN ZUM ZOOMEN"),paper,w-140);
    mapUI.render(fps,std::max(550,w-115));
}

void TileScene::renderWarning(int w,int h) {
    if (!skeleton.raiders() && !skeleton.downTime() && (!skeleton.approaching() || skeleton.nextRaid()>25)) return;
    Text text(2,gold,1,renderer);
    const auto warning=status(skeleton)+i18n::tr("   /   RATHAUS ")+std::to_string(skeleton.hall().health)+i18n::tr(" LP");
    text.fitLabel(warning,w-38,16,2);
    text.drawText(19,h-32,warning,true,ink,9);
}

void TileScene::restartRegion() {
    backupFailed=true;
    if (villageSave.empty() || !saveVillage()) return;
    auto archive=villageSave;
    archive+=".defeated-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+".bak";
    std::error_code ec;
    if (std::filesystem::exists(archive,ec) || ec) return;
    std::filesystem::rename(villageSave,archive,ec);
    if (ec) return;
    // The retiring scene must not recreate its old save from the destructor.
    villageSave.clear();
    sceneManager.replaceAfterEvent(std::make_unique<TileScene>(renderer,sceneManager,region));
}

// Stretch the remaining wind-up, never the damage itself. Multiple hits and
// interrupted attacks use the current battle clock on every simulation step.
double TileScene::approachFall(double dt) {
    using namespace DefeatShot;
    const auto left=skeleton.lethalHallHitIn(.46f);
    const auto step=std::clamp(dt,0.,.25)*fps;
    if (!left) {
        fallFrame=std::max(0.,fallFrame-2*step);
        return dt;
    }
    if (!fallFrame) {
        dragStart.reset();
        panStart.reset();
        draggingSelection=false;
        if (!hallImpact) hallImpact.reset(FigureAnimations::load(renderer,"assets/village_hall_impact.png"));
    }
    const float previous=sample(strike,fallFrame);
    fallFrame=std::min(contact,fallFrame+step);
    if (fallFrame==contact || previous>=1) return std::min(double(left),dt);
    return left*(sample(strike,fallFrame)-previous)/(1-previous);
}

void TileScene::updateFall(double dt) {
    using namespace DefeatShot;
    const double next=fallFrame+std::clamp(dt,0.,.25)*fps;
    const float elapsed=.23f*(sample(follow,next-contact)-sample(follow,fallFrame-contact));
    skeleton.finishHallStrike(elapsed);
    tileRenderer.update(elapsed);
    campArt.update(elapsed);
    if (next>=DefeatShot::film) {
        fallFrame=0;
        endingTime=(next-DefeatShot::film)/fps;
    } else fallFrame=next;
}

static void fadeToBlack(SDL_Renderer* renderer,double frame) {
    const auto alpha=Uint8(std::lround(255*DefeatShot::sample(DefeatShot::black,frame-DefeatShot::contact)));
    if (!alpha) return;
    SDL_BlendMode previous;
    SDL_GetRenderDrawBlendMode(renderer,&previous);
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer,0,0,0,alpha);
    SDL_RenderFillRect(renderer,nullptr);
    SDL_SetRenderDrawBlendMode(renderer,previous);
}

void TileScene::renderFall(int w,int h) {
    using namespace DefeatShot;
    // Keep the playable camera intact in case the defenders save the hall.
    const Camera start=camera;
    const auto hall=projectFoot(skeleton.hall().position);
    const auto box=campArt.spriteBounds(StrategyCampaign::Hall,false,hall,2);
    const float x=box.x+box.w*.5f, y=box.y+box.h*.58f;
    const float aim=sample(pan,fallFrame);
    const float target=std::min({Camera::maxZoom,w*.64f/box.w,h*.68f/box.h});
    camera.zoom=std::lerp(start.zoom,target,sample(zoom,fallFrame));
    camera.offsetX=std::lerp(x*start.zoom+start.offsetX,w*.5f,aim)-x*camera.zoom;
    camera.offsetY=std::lerp(y*start.zoom+start.offsetY,h*.5f,aim)-y*camera.zoom;
    renderVillage(w,h);
    camera=start;
    fadeToBlack(renderer,fallFrame);
    if (fallFrame>=63 && !film) prepareFilm(false);
}

void TileScene::handleEnding(SDL_Event& event,int w,int h) {
    if (endingTime>=storyDuration) {
        if (!endingUI.handleEvent(event,w,h) && event.type==SDL_EVENT_KEY_DOWN &&
            event.key.scancode==SDL_SCANCODE_ESCAPE) returnToWorld();
        return;
    }
    if ((event.type==SDL_EVENT_KEY_DOWN && (event.key.scancode==SDL_SCANCODE_SPACE ||
         event.key.scancode==SDL_SCANCODE_ESCAPE)) || event.type==SDL_EVENT_FINGER_UP ||
        (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT))
        endingTime=storyDuration;
}

void TileScene::prepareFilm(bool grove) {
    using C=StrategyCampaign;
    VillageFilm take{tileModel,houses[0],dayCycle.light(),int(skeleton.ending()),skeleton.playerLevel(),1,grove,{}};
    if (grove) {
        // Find an actual surviving stand in this region. Look out from a
        // dry clearing, preserving the local elevation and felled trees.
        const auto center=TileModel::worldToTile(take.hall.x,take.hall.y);
        float best=0;
        for (int dy=-40;dy<=40;++dy) for (int dx=-40;dx<=40;++dx) {
            const int x=int(center.x)+dx,y=int(center.y)+dy;
            if (x<6 || y<6 || x>=TILE_SIZE-4 || y>=TILE_SIZE-4) continue;
            const auto tree=tileModel.tree(y*TILE_SIZE+x);
            if (!tree) continue;
            const auto clearing=TileModel::tileToWorld(x-4,y-4);
            if (!tileModel.fitsSurface(clearing,false) || !tileModel.canOccupy(clearing)) continue;
            float score=2.f-std::hypot(float(dx),float(dy))*.025f;
            for (int row=-2;row<=2;++row) for (int col=-2;col<=2;++col)
                if (tileModel.tree((y+row)*TILE_SIZE+x+col)) ++score;
            if (score>best) {
                best=score;
                take.hall=TileModel::tileToWorld(x-1,y-1);
            }
        }
    }
    for (const auto& building:bases.buildings) {
        if (building.enemy || building.kind==C::Hall) continue;
        const VillageUpgrades::Target site{VillageUpgrades::Village,buildingSlot(building)};
        if (upgrades.health(site).first>0)
            take.sites.push_back({building.foot,building.kind,upgrades.level(site),false});
    }
    for (const auto& f:skeleton.fighters()) {
        if (f.isBuilding() && f.health>0) take.sites.push_back({f.position,f.kind,f.level,true});
        if (take.ending==2 ? f.isGolem() : f.kind==C::DarkMarshal) take.opponentLevel=f.level;
    }
    film.reset();
    film=std::make_unique<Sunrise>(renderer,take);
    inGrove=grove;
}

void TileScene::renderEnding(int w,int h) {
    struct Story {
        const char* title;
        std::array<const char*,5> lines;
    };
    static constexpr Story films[]{
        {"DIE LETZTE FLUCHT",
            {"Im Turm verstummt die Glocke.", "Ein einziger Samen bleibt.",
             "Die Wachen kommen.", "Du folgst seinem Licht.", "Hier wird wieder etwas wachsen."}},
        {"ERWACHEN IM MONDHAIN",
            {"Brummfels holt zum letzten Schritt aus.", "Der Boden gibt nach.", "Ein Licht zwischen den Zweigen.",
             "Ein Tropfen weckt dich.", "Wie bist du hierhergekommen?"}},
        {"DIE GNADE DES MARSCHALLS",
            {"Die Halle schweigt.", "Der Marschall sammelt seine Kraft.",
             "Er erkennt das Licht in dir.", "Er laesst dich gehen.", "Geh. Lass wieder etwas wachsen."}}
    };
    const auto& scene=films[static_cast<int>(skeleton.ending())-1];
    SDL_SetRenderDrawColor(renderer,10,10,26,255);
    SDL_RenderClear(renderer);
    const bool awakening=skeleton.ending()==SkeletonEncounter::Ending::Awakening;
    const bool grove=awakening && endingTime>=2*shotSeconds;
    if (!film || inGrove!=grove) prepareFilm(grove);
    film->render(renderer,w,h,endingTime,sceneManager.settings.quality);
    const float scale=std::min(w/480.f,h/270.f);
    const float top=std::round((h-240*scale)*.5f);

    const auto label=[&](const char* line,float y,SDL_Color color,int font) {
        Text text(font,color,1,renderer);
        text.fitLabel(line,w-16,top-2,font);
        text.drawText(std::round((w-text.measureTextWidth(line))*.5f),
                      std::round(y-text.labelHeight(line)*.5f),line,false);
    };
    const int font=std::clamp(int(scale*1.8f),1,4);
    if (endingTime<storyDuration) {
        const int shot=std::min(4,int(endingTime/shotSeconds));
        if (shot==0) label(i18n::tr(scene.title),top*.5f,gold,font);
        const auto line=i18n::tr(scene.lines[shot]);
        if (*line) label(line,h-top*.5f,paper,font);
        if (shot==0 && w>=520) {
            Text hint(w>=740?2:1,{176,173,190,255},1,renderer);
            const char* skip=i18n::tr("KLICK / LEERTASTE");
            hint.drawText(float(w-12-hint.measureTextWidth(skip)),std::round((top-hint.lineHeight())*.5f),skip,false);
        }
    } else {
        label(backupFailed ? i18n::tr("SICHERUNG FEHLGESCHLAGEN. KEIN NEUSTART.") :
              i18n::tr("NEUSTART SICHERT NUR DIESES GEBIET UND SETZT ES ZURUECK."),top*.5f,gold,font);
        endingUI.render(0,w+10);
    }
    fadeToBlack(renderer,DefeatShot::film+endingTime*DefeatShot::fps);
    if (awakening && std::abs(endingTime-2*shotSeconds)<.8)
        fadeToBlack(renderer,DefeatShot::film+std::abs(endingTime-2*shotSeconds)*DefeatShot::fps);
}
