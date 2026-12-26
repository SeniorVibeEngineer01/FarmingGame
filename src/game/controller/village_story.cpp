#include "tile_scene.h"
#include "game/i18n/language.h"
#include "story_memory.h"
#include "game/controller/map_camera.h"
#include <sstream>
#include <limits>

namespace {
using Tale=FourthBeat;
using C=StrategyCampaign;
constexpr SDL_Color ivory{255,248,213,255}, gold{255,206,100,255}, mint{111,239,205,255};
constexpr float stops[]{64,192,320,448,672};
}

StoryMemory::StoryMemory(SDL_Renderer* r)
    : renderer(r),art(FigureAnimations::load(r,"assets/story_works.png"),SDL_DestroyTexture),
      hero(r),marshal(r,C::DarkMarshal),bee(r,C::Bee),golem(r,C::Guard) {
    hero.faceWhileIdle(1);
}

void StoryMemory::update(double dt,const Tale& tale) {
    if (last!=tale.step) {
        age=0;
        last=tale.step;
        if (last==Tale::Clash || last==Tale::Repeat || last==Tale::Rattle)
            hero.playAttack(false,{1,0},1.35f);
    }
    const float elapsed=std::clamp(float(dt),0.f,.25f);
    clock+=elapsed;
    const float takeoff=tale.step==Tale::Ray?.55f:.38f;
    if ((tale.step==Tale::Ray || tale.step==Tale::Stomp) && age<takeoff && age+elapsed>=takeoff)
        hero.jump();
    age+=elapsed;
    hero.update(elapsed,0,0,0);
    for (auto* actor:{&marshal,&bee,&golem}) actor->update(elapsed);
}

void StoryMemory::draw(SDL_FRect box,const Tale& tale) {
    if (!art || box.w<=0) return;
    const SDL_Rect clip{int(box.x),int(box.y),int(box.w),int(box.h)};
    SDL_SetRenderClipRect(renderer,&clip);
    // The four cradles are arranged by sibling, not by the dates of the machines.
    if (tale.step==Tale::Scar || tale.step==Tale::Memory || (tale.step==Tale::Repeat && age>=1.35f)) {
        constexpr float cradle[]{44,194,119,269};
        const bool memory=tale.step==Tale::Memory;
        const float t=std::min(age/3.f,1.f);
        const float width=(memory?140.f:320.f)-std::round(20*t*(2-t));
        const float height=std::round(width/3);
        const float center=memory?cradle[tale.station]:160;
        const SDL_FRect src{std::clamp(center-width/2,0.f,320-width),896+58-height/2,width,height};
        SDL_RenderTexture(renderer,art.get(),&src,&box);
        SDL_SetRenderClipRect(renderer,nullptr);
        return;
    }
    const float s=box.w/320;
    const bool lab=tale.inLab(), lift=tale.step>=Tale::Shaft && tale.step<=Tale::Descent;
    const bool core=tale.step>=Tale::Door && tale.step!=Tale::Silence;
    const float cam=lab?std::clamp(stops[tale.station]-160,0.f,512.f):core?512:0;
    const auto point=[&](float x,float y) {
        return SDL_FPoint{std::round(box.x+(x-cam)*s),std::round(box.y+(y-9)*s)};
    };
    const auto image=[&](SDL_FRect src,float x,float y) {
        const auto top=point(x,y);
        const SDL_FRect dst{top.x,top.y,std::round(src.w*s),std::round(src.h*s)};
        SDL_RenderTexture(renderer,art.get(),&src,&dst);
    };
    if (lab || core) {
        if (cam<512) image({0,256,512,128},0,0);
        if (cam>192) {
            image({0,384,320,128},512,0);
            image({0,float(512+32*(int(clock/.14f)%8)),32,32},656,35);
        }
    } else image({0,lift?128.f:tale.step==Tale::Silence?768.f:0.f,320,128},0,0);

    const bool group=lift || core || tale.ended();
    const float home=lab?stops[tale.station]-38:cam+(group?113.f:96.f);
    const auto foot=point(home,108);
    const auto foe=point(cam+(group?181.f:228.f),106);
    const auto rock=point(cam+266,107);
    const auto actor=[&](StrategySprites::Atlas& atlas,C::Kind kind,SDL_FPoint anchor,bool attacking) {
        C::Entity e;
        e.kind=kind;
        // The camp sheet stores the marshal only in its second faction.
        // This is a sprite selector even after he has joined the party.
        e.enemy=kind==C::DarkMarshal;
        StrategySprites::UnitMotion motion;
        motion.heading={(kind==C::Bee && tale.step!=Tale::Needle) || (kind==C::DarkMarshal && lift) ? 1.f:-1.f,0};
        if (kind==C::Guard) motion.look=TroopLook::Brummfels;
        if (attacking && age<1.6f) {
            motion.clip=StrategySprites::UnitClip::Attack;
            motion.phase=age/1.6f;
            motion.attackVariant=kind==C::DarkMarshal?3:0;
            motion.missed=!core;
            motion.attackTarget=core?point(672,51):SDL_FPoint{foot.x,foot.y-9*s};
        }
        if (kind!=C::Bee) CharacterAnimation::renderGroundShadow(renderer,anchor,kind==C::Guard?2*s:s);
        atlas.draw(renderer,e,anchor,s*2,{255,255,255,255},motion);
    };
    if (group) actor(golem,C::Guard,rock,tale.step==Tale::Stomp || tale.step==Tale::Circuit);
    if (!lab && tale.step>=Tale::Order)
        actor(marshal,C::DarkMarshal,foe,tale.step==Tale::Ray || tale.step==Tale::Signal);
    if (tale.step>=Tale::Needle && !lab)
        actor(bee,C::Bee,point(cam+(tale.step==Tale::Needle?201.f:49.f),82),false);
    hero.render(renderer,foot.x-32*s,foot.y-58*s,2*s);
    if (tale.step==Tale::Clash || tale.step==Tale::Repeat || tale.step==Tale::Rattle)
        hero.renderImpact(renderer,foot,tale.step==Tale::Rattle?rock:foe,26,s);
    SDL_SetRenderClipRect(renderer,nullptr);
}

namespace {
struct Layout {
    float s;
    SDL_FRect prompt, toggle, panel, scene, text, close;
    float top;
    Layout(int w,int h) {
        const auto hud=VillagePanel::layout(w,h);
        top=hud.dock().h+10;
        toggle=hud.chronicle();
        s=std::clamp(std::min(w/720.f,h/480.f),1.f,1.8f);
        const float width=std::min(w-16.f,850*s);
        const float pw=std::min(w-18.f,322*s);
        prompt={(w-pw)/2,h-44-41*s,pw,41*s};
        const bool wide=w>=570 && h>=360;
        const float picture=wide ? std::min(width*.36f,255*s) : h>=560 ? std::min(width-18,330.f) : 0;
        const float extra=wide ? 0 : picture/3;
        const float height=std::min(h-12.f,extra+178*s);
        panel={(w-width)/2,h-height-8,width,height};
        close={panel.x+width-49*s,panel.y+6*s,40*s,32*s};
        scene={wide?panel.x+10*s:(w-picture)/2,panel.y+40*s,picture,picture/3};
        const float offset=wide ? picture+21*s : 12*s;
        text={panel.x+offset,panel.y+40*s+extra,width-offset-12*s,height-extra-89*s};
    }
    SDL_FRect marker(SDL_FPoint foot,float zoom,bool enemy) const {
        const SDL_FRect icon{foot.x-12*s,foot.y-(enemy?59:84)*zoom-29*s,24*s,24*s};
        if (icon.y<=top || icon.y+icon.h>=prompt.y) return {};
        return icon;
    }
    SDL_FRect answer(int index,int count) const {
        const float width=(panel.w-16*s)/count;
        return {panel.x+9*s+width*index,panel.y+panel.h-43*s,width-2*s,34*s};
    }
};

StoryLine dialogue(const Tale& tale,bool importing) {
    if (importing) return {"DER VIERTE SCHLAG",
        "Im alten Spielstand liegt eine Erinnerung. Willst du sie in diesem Dorf fortsetzen? Dein Dorf bleibt erhalten.",
        "FORTSETZEN","VON VORN"};
    return tale.line();
}
} // namespace

void TileScene::loadStoryArt() {
    book.reset(FigureAnimations::load(renderer,"assets/chronicle.png"));
    storyFrame.reset(FigureAnimations::load(renderer,"assets/menu.png"));
}

TileScene::Objective TileScene::objective() const {
    const auto hero=player->getFootPosition();
    const auto gap=[&](SDL_FPoint p){ return std::hypot(p.x-hero.x,p.y-hero.y); };
    auto progress=tale.value_or(Tale{});
    if (progress.exploring() && progress.memories==Tale::complete) progress.station=Tale::generator;
    const auto place=progress.destination();
    if (place==Tale::Marshal || place==Tale::Golem) {
        for (const auto& foe:skeleton.fighters()) {
            if (place==Tale::Marshal ? foe.kind!=C::DarkMarshal : !foe.isGolem()) continue;
            // A squad can recover the memory even if it defeated this
            // boss before the player enabled the story.
            const bool met=gap(foe.position)<=155 || foe.health<foe.maxHealth();
            const bool started=progress.step!=Tale::Order && progress.step!=Tale::Shaft;
            return {place,foe.position,0,met || started};
        }
    }

    const auto site=[&](Tale::Place destination) {
        if (destination==Tale::Barracks) return barracks[0];
        if (destination==Tale::Depot) return depots[0];
        if (destination==Tale::Mine || destination==Tale::Tower) {
            const auto kind=destination==Tale::Mine ? C::Mine : C::Tower;
            for (const auto& building:bases.buildings)
                if (!building.enemy && building.kind==kind) return building.foot;
        }
        return houses[0];
    };
    const auto foot=site(place);
    const bool arrived=gap(foot)<=74 || progress.ended();
    Objective next{place,foot,progress.station,arrived};
    if (progress.exploring() && progress.memories!=Tale::complete) {
        // Each live building carries one fragment. The player can take any
        // route, including arriving at the mine straight from the descent.
        auto search=progress;
        float nearest=std::numeric_limits<float>::max();
        for (search.station=0;search.station<Tale::generator;++search.station) {
            if (search.visited()) continue;
            const auto target=site(search.destination());
            const float distance=gap(target);
            if (distance<nearest) {
                nearest=distance;
                next={search.destination(),target,search.station,distance<=74};
            }
        }
    }
    return next;
}

void TileScene::followStory(int w,int h) {
    const auto goal=objective();
    if (!skeleton.remainingPlayerHealth()) return;
    if (!goal.ready) {
        // Scout a hostile camp without ordering a lone hero into battle.
        // For a friendly site, use the same pathfinder as a ground order.
        if (!goal.enemy()) {
            selected={0};
            orderGroup(std::nullopt,{goal.foot.x,goal.foot.y+22});
        }
        const auto look=projectFoot(goal.foot);
        freeCam=true;
        panel.following=-1;
        camera.zoom=std::clamp(camera.zoom,1.f,2.f);
        camera.offsetX=w*.5f-look.x*camera.zoom;
        camera.offsetY=h*.5f-look.y*camera.zoom;
        MapViewport{w,h}.limitVillage(camera,tileModel);
        return;
    }
    if (!tale) tale.emplace();
    if (tale->exploring()) tale->station=goal.station;
    if (!memory) memory=std::make_unique<StoryMemory>(renderer);
    memory->update(0,*tale);
    reading=true;
    response=0;
    cameraPan={};
    hovered.reset();
    dragStart.reset();
    panStart.reset();
    draggingSelection=false;
}

void TileScene::respond(int answer) {
    if (legacyTale) {
        if (!answer) tale=legacyTale;
        legacyTale.reset();
        reading=false;
    } else if (tale->ended() && !answer) {
        reading=false;
        sceneManager.chronicle=SceneManager::Hidden;
    } else {
        const auto before=tale->destination();
        const bool returning=tale->step==Tale::Memory || tale->ended();
        // Inspect the machine at this building.
        tale->choose(answer);
        if (returning || before!=tale->destination()) reading=false;
        if (reading) memory->update(0,*tale);
    }
    response=0;
    skeleton.setTruces(tale->allies());
    storySaveFailed=!saveVillage();
}

bool TileScene::storyClick(SDL_FPoint point,int w,int h) {
    const Layout layout(w,h);
    if (panel.menuOpen && SDL_PointInRectFloat(&point,&layout.toggle)) {
        sceneManager.chronicle=sceneManager.chronicle==SceneManager::Following ?
            SceneManager::Hidden : SceneManager::Following;
        panel.close();
        return true;
    }
    if (sceneManager.chronicle!=SceneManager::Following || panel.active() || noticeTime>0) return false;
    if (!SDL_PointInRectFloat(&point,&layout.prompt)) {
        const auto goal=objective();
        const auto icon=layout.marker(workerFoot(goal.foot),camera.zoom,goal.enemy());
        if (goal.ready || !book || !SDL_PointInRectFloat(&point,&icon)) return false;
    }
    followStory(w,h);
    return true;
}

bool TileScene::storyEvent(const SDL_Event& event,int w,int h) {
    const bool key=event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat;
    const bool enter=key && (event.key.scancode==SDL_SCANCODE_RETURN || event.key.scancode==SDL_SCANCODE_KP_ENTER);
    if (!reading) {
        if (!enter || panel.active() || noticeTime>0 || sceneManager.chronicle!=SceneManager::Following) return false;
        followStory(w,h);
        return true;
    }
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) storySaveFailed=!saveVillage();
    const auto line=dialogue(*tale,legacyTale.has_value());
    const int count=line.second ? 2 : 1;
    const Layout layout(w,h);
    if (key) {
        if (event.key.scancode==SDL_SCANCODE_ESCAPE) reading=false;
        else if (enter || event.key.scancode==SDL_SCANCODE_SPACE) respond(response);
        else if (event.key.scancode==SDL_SCANCODE_LEFT || event.key.scancode==SDL_SCANCODE_RIGHT)
            response=(response+1)%count;
    } else {
        SDL_FPoint point;
        const bool hover=event.type==SDL_EVENT_MOUSE_MOTION;
        if (hover) point={event.motion.x,event.motion.y};
        else if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_LEFT)
            point={event.button.x,event.button.y};
        else if (event.type==SDL_EVENT_FINGER_UP) point={event.tfinger.x*w,event.tfinger.y*h};
        else return true;
        if (!hover && SDL_PointInRectFloat(&point,&layout.close)) reading=false;
        for (int i=0;i<count;++i) {
            const auto button=layout.answer(i,count);
            if (!SDL_PointInRectFloat(&point,&button)) continue;
            if (hover) response=i;
            else respond(i);
            break;
        }
    }
    return true;
}

void TileScene::drawStory(int w,int h) {
    const bool following=sceneManager.chronicle==SceneManager::Following;
    if (!reading && !panel.menuOpen && (!following || panel.active() || noticeTime>0)) return;
    const Layout layout(w,h);
    const float s=layout.s;
    const auto button=[&](SDL_FRect box,bool active) {
        const SDL_FRect src{0,active?24.f:0.f,160,24};
        SDL_RenderTexture9Grid(renderer,storyFrame.get(),&src,12,12,6,6,s,&box);
    };
    const auto label=[&](const std::string& value,SDL_FRect box,SDL_Color color) {
        int size=int(std::round(2*s));
        Text font(size,color,1,renderer);
        while (size>1 && (font.measureTextWidth(value)>box.w-4 || font.lineHeight()>box.h-2)) font.setScale(--size);
        font.drawText(std::round(box.x+(box.w-font.measureTextWidth(value))/2),
                      std::round(box.y+(box.h-font.lineHeight())/2),value,false);
    };
    if (!reading) {
        const auto box=panel.menuOpen ? layout.toggle : layout.prompt;
        button(box,SDL_PointInRectFloat(&pointer,&box));
        const float side=std::min(32*s,box.h-6);
        const SDL_FRect icon{box.x+6,box.y+(box.h-side)/2,side,side};
        if (book) SDL_RenderTexture(renderer,book.get(),nullptr,&icon);
        if (panel.menuOpen) {
            label(following?i18n::tr("STORY AUSBLENDEN"):i18n::tr("STORY EINBLENDEN"),
                  {box.x+side+10,box.y,box.w-side-14,box.h},ivory);
            return;
        }
        const auto goal=objective();
        constexpr const char* names[]{"RATHAUS","MARSCHALL","BRUMMFELS","MINE","WACHTURM","KASERNE","ERZLAGER"};
        constexpr const char* objectives[]{
            "HELD ZUM RATHAUS SCHICKEN","MIT DEM HELDEN ZUM MARSCHALL","MIT DEM HELDEN ZU BRUMMFELS",
            "HELD ZUR MINE SCHICKEN","HELD ZUM WACHTURM SCHICKEN","HELD ZUR KASERNE SCHICKEN",
            "HELD ZUM ERZLAGER SCHICKEN"};
        static_assert(std::size(names)==std::size(objectives));
        std::string text=goal.ready ? i18n::format("LESEN   /   {0}",{i18n::tr(names[goal.place])}) :
            i18n::tr(objectives[goal.place]);
        if (!skeleton.remainingPlayerHealth()) text=i18n::tr("WARTE AUF DEN HELDEN");
        if (tale && tale->ended()) text=i18n::tr("EPILOG LESEN");
        const std::string hint=storySaveFailed?i18n::tr("SPEICHERN FEHLGESCHLAGEN"):
            !goal.ready && goal.enemy()?i18n::tr("ZIEL ANZEIGEN"):
            tale && tale->exploring()?i18n::format("WERK NULL   /   {0} VON 4",{std::to_string(tale->found())}):i18n::tr("DER VIERTE SCHLAG");
        label(hint,{box.x+side+8,box.y+3,box.w-side-16,box.h*.43f},gold);
        label(text,{box.x+side+8,box.y+box.h*.46f,box.w-side-16,box.h*.46f},ivory);
        if (!goal.ready) {
            const auto marker=layout.marker(workerFoot(goal.foot),camera.zoom,goal.enemy());
            if (book && marker.w>0)
                SDL_RenderTexture(renderer,book.get(),nullptr,&marker);
        }
        return;
    }
    const auto line=dialogue(*tale,legacyTale.has_value());
    const SDL_FRect src{0,73,32,32};
    SDL_RenderTexture9Grid(renderer,storyFrame.get(),&src,4,4,4,5,s,&layout.panel);
    memory->draw(layout.scene,*tale);
    label(storySaveFailed?i18n::tr("SPEICHERN FEHLGESCHLAGEN"):i18n::tr(line.voice),
          {layout.panel.x+8*s,layout.panel.y+6*s,layout.panel.w-61*s,30*s},mint);
    button(layout.close,false);
    label("X",layout.close,ivory);
    int size=int(std::round(2*s));
    Text font(size,ivory,1,renderer);
    std::vector<std::string> lines;
    while (true) {
        lines.clear();
        font.setScale(size);
        std::istringstream input(i18n::tr(line.words));
        for (std::string word;input>>word;) {
            if (lines.empty() || font.measureTextWidth(lines.back()+" "+word)>layout.text.w)
                lines.push_back(word);
            else lines.back()+=" "+word;
        }
        if (size==1 || lines.size()*8*size<=layout.text.h) break;
        --size;
    }
    float y=layout.text.y+(layout.text.h-lines.size()*8*size)*.5f;
    for (const auto& words:lines) {
        font.drawText(layout.text.x,std::round(y),words,false);
        y+=8*size;
    }
    const int count=line.second?2:1;
    for (int i=0;i<count;++i) {
        const auto option=layout.answer(i,count);
        button(option,response==i);
        label(i18n::tr(i?line.second:line.first),option,response==i?gold:ivory);
    }
}
