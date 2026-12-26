#include "tile_scene.h"
#include "map_camera.h"
#include "scene_factory.h"
#include "game/view/defeat_shot.h"
#include <chrono>

namespace {
constexpr SDL_Color ink{22,28,47,235}, paper{255,242,208,255}, gold{255,202,100,255}, mint{132,246,193,255};
constexpr std::array names{"HEIMAT","MARSCHALL","BRUMMFELS"};

void centered(Text& text,float x,float y,const std::string& line) {
    text.drawText(std::round(x-text.measureTextWidth(line)*.5f),y,line,true,ink,6);
}

std::string status(const SkeletonEncounter& battle) {
    const auto seconds=[](float time) { return std::to_string(int(std::ceil(time)))+" S"; };
    if (battle.downTime()>0) return "HELD KEHRT IN "+seconds(battle.downTime())+" ZURUECK";
    if (const int count=battle.raiders()) return "ANGRIFF   /   "+std::to_string(count)+" FEINDE UNTERWEGS";
    if (const int base=battle.approaching()) return std::string(names[base])+" GREIFT IN "+seconds(battle.nextRaid())+" AN";
    return "KEIN ANGRIFF IN SICHT";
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
        if (!f.isBuilding() && f.health>0 && !f.raiding) pin(4,f.position,size);
    }
    for (int base=0;base<3;++base) {
        const auto p=pin(health[base]?base:6,houses[base],size+1);
        Text label(int(size),base==0?mint:paper,1,renderer);
        centered(label,p.x,p.y-17-12*size,std::string(names[base])+"  "+
            (health[base]?std::to_string(health[base])+" LP":"GEFALLEN"));
    }
    for (const auto& f:skeleton.fighters()) if (f.raiding && f.health>0) pin(5,f.position,size+1);
}

void TileScene::renderOverview(int w,int h,double fps) {
    fitOverview(w,h);
    renderVillage(w,h);
    drawOverviewPins(w,h);

    Text title(w>=520?2:1,gold,1,renderer);
    title.drawText(18,16,"GEBIET "+std::to_string(region.x/PIXEL_SIZE)+" / "+std::to_string(region.y/PIXEL_SIZE)+
                   "    "+status(skeleton),true,ink,9);
    title.setColor(paper);
    title.setScale(w>=940?2:1);
    title.drawText(18,43,"GRUEN  VERBUENDETE     ROT  FEINDE     GOLD  ANGREIFER",true,ink,9);
    title.drawText(18,h-29,"ORT ANKLICKEN ZUM ZOOMEN",true,ink,9);
    mapUI.render(fps,std::max(550,w-115));
}

void TileScene::renderWarning(int w,int h) {
    if (!skeleton.raiders() && !skeleton.downTime() && (!skeleton.approaching() || skeleton.nextRaid()>25)) return;
    Text text(w>=740?2:1,gold,1,renderer);
    text.drawText(19,h-32,status(skeleton)+"   /   RATHAUS "+std::to_string(skeleton.hall().health)+" LP",true,ink,9);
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
    if (next>=film) {
        fallFrame=0;
        endingTime=(next-film)/fps;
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

void TileScene::renderEnding(int w,int h) {
    struct Story {
        const char* prefix;
        const char* title;
        std::array<const char*,5> lines;
    };
    static constexpr Story films[]{
        {"assets/village_escape_","DIE LETZTE FLUCHT",
            {"Im Turm verstummt die Glocke.", "Ein einziger Samen bleibt.",
             "Hinter dir bricht der Steg.", "", "Am Horizont liegt fruchtbares Land."}},
        {"assets/village_awakening_","ERWACHEN IM MONDHAIN",
            {"Brummfels holt zum letzten Schritt aus.", "", "Ein Tropfen weckt dich.",
             "Die Luft riecht nach Regen.", "Du kennst diesen Wald nicht."}},
        {"assets/village_pardon_","DIE GNADE DES MARSCHALLS",
            {"Die Halle schweigt.", "Der Marschall hebt die Klinge.",
             "", "Das Schwert sinkt.", "Geh. Lass wieder etwas wachsen."}}
    };
    const auto& film=films[static_cast<int>(skeleton.ending())-1];
    SDL_SetRenderDrawColor(renderer,10,10,26,255);
    SDL_RenderClear(renderer);

    // Each 4x5 page fits a 2048px texture. Keep only the current page and its successor.
    constexpr int width=480, height=240, columns=4, perPage=columns*5;
    const int frame=std::min(storyFrames-1,static_cast<int>(endingTime/frameSeconds));
    const int page=frame/perPage, cell=frame%perPage;
    const auto loadPage=[&](int index) {
        const auto path=film.prefix+std::to_string(index)+".png";
        return FigureAnimations::load(renderer,path.c_str());
    };
    if (page!=storyPage) {
        if (page==storyPage+1 && nextStoryPage) story=std::move(nextStoryPage);
        else {
            nextStoryPage.reset();
            story.reset(loadPage(page));
        }
        storyPage=page;
    }
    if (cell==perPage-5 && !nextStoryPage && (page+1)*perPage<storyFrames)
        nextStoryPage.reset(loadPage(page+1));

    const float scale=std::min(w/480.f,h/270.f);
    const float top=std::round((h-height*scale)*.5f);
    const SDL_FRect image{std::round((w-width*scale)*.5f),top,width*scale,height*scale};
    const SDL_FRect source{float(cell%columns*width),float(cell/columns*height),width,height};
    if (story) SDL_RenderTexture(renderer,story.get(),&source,&image);

    const auto label=[&](const char* line,float y,SDL_Color color,int font) {
        Text text(font,color,1,renderer);
        while (text.getScale()>1 && text.measureTextWidth(line)>w-16) text.setScale(text.getScale()-1);
        text.drawText(std::round((w-text.measureTextWidth(line))*.5f),
                      std::round(y-text.lineHeight()*.5f),line,false);
    };
    const int font=std::clamp(int(scale*1.8f),1,4);
    if (endingTime<storyDuration) {
        const int shot=frame/framesPerShot;
        if (shot==0) label(film.title,top*.5f,gold,font);
        const auto line=film.lines[shot];
        if (*line) label(line,h-top*.5f,paper,font);
        if (shot==0 && w>=520) {
            Text hint(w>=740?2:1,{176,173,190,255},1,renderer);
            const char* skip="KLICK / LEERTASTE";
            hint.drawText(float(w-12-hint.measureTextWidth(skip)),std::round((top-hint.lineHeight())*.5f),skip,false);
        }
    } else {
        label(backupFailed ? "SICHERUNG FEHLGESCHLAGEN. KEIN NEUSTART." :
              "NEUSTART SICHERT NUR DIESES GEBIET UND SETZT ES ZURUECK.",top*.5f,gold,font);
        endingUI.render(0,w+10);
    }
    fadeToBlack(renderer,DefeatShot::film+endingTime*DefeatShot::fps);
}
