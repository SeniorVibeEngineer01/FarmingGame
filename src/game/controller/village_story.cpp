#include "tile_scene.h"
#include "game/i18n/language.h"
#include "story_memory.h"
#include "game/controller/map_camera.h"
#include "game/view/defeat_shot.h"
#include <limits>

namespace {
using Tale=FourthBeat;
using C=StrategyCampaign;
constexpr SDL_Color ivory{255,248,213,255}, gold{255,222,130,255}, mint{111,239,205,255};
constexpr float stops[]{64,192,320,448,672};
}

StoryMemory::StoryMemory(SDL_Renderer* r)
    : renderer(r),art(FigureAnimations::load(r,"assets/story_works.png"),SDL_DestroyTexture),
      press(FigureAnimations::load(r,"assets/story_override.png"),SDL_DestroyTexture),
      shaft(FigureAnimations::load(r,"assets/story_shaft.png"),SDL_DestroyTexture),
      hero(r),marshal(r,C::DarkMarshal),bee(r,C::Bee),golem(r,C::Guard) {
    hero.faceWhileIdle(1);
}

void StoryMemory::begin(const Tale& tale,bool importing) {
    trial.begin(tale,importing);
    if (tale.step==Tale::Clash || tale.step==Tale::Repeat || tale.step==Tale::Rattle)
        contact=hero.playAttack(false,{1,0},1.35f);
}

bool StoryMemory::update(double dt,const Tale& tale) {
    const float elapsed=std::clamp(float(dt),0.f,.25f);
    clock+=elapsed;
    if ((tale.step==Tale::Order || tale.step==Tale::Stomp) && trial.success>0 && !hero.isJumping())
        hero.jump();
    trial.tick(elapsed);
    hero.update(elapsed,0,0,0);
    for (auto* actor:{&marshal,&bee,&golem}) actor->update(elapsed);
    if (trial.task!=StoryTrial::Film) return trial.success>=.65f;
    const auto length=std::char_traits<char>::length(i18n::tr(tale.line().words));
    return trial.age>=std::clamp(1.5f+length/18.f,4.5f,11.f);
}

void StoryMemory::draw(SDL_FRect box,const Tale& tale) {
    if (!art || box.w<=0 || box.h<=0) return;
    const float age=trial.age;
    const SDL_Rect clip{int(box.x),int(box.y),int(box.w),int(box.h)};
    SDL_SetRenderClipRect(renderer,&clip);
    const float push=DefeatShot::sample(DefeatShot::zoom,age*8);
    const float pan=DefeatShot::sample(DefeatShot::pan,age*5);
    // Keep pixels square on wide and tall displays. Move the lens, not
    // individual actors, so the end of a beam stays glued to its target.
    const auto insert=[&](SDL_FRect source,float x,float y,float zoom) {
        const float k=std::max(box.w/source.w,box.h/source.h)*zoom;
        const float width=box.w/k,height=box.h/k;
        const SDL_FRect crop{source.x+std::clamp(x-width*.5f,0.f,std::max(0.f,source.w-width)),
                             source.y+std::clamp(y-height*.5f,0.f,std::max(0.f,source.h-height)),width,height};
        SDL_RenderTexture(renderer,art.get(),&crop,&box);
    };
    if (press && (tale.step==Tale::Consent || tale.step==Tale::Refusal || tale.step==Tale::Blank)) {
        const int frame=tale.step==Tale::Consent?0:std::min(15,int(age/.11f));
        const float k=std::max(box.w/240,box.h/96)*(1.f+.12f*push);
        const SDL_FRect src{240.f*(frame%4),96.f*(frame/4),240,96};
        const SDL_FRect dst{box.x+(box.w-240*k)/2,box.y+(box.h-96*k)/2,240*k,96*k};
        SDL_RenderTexture(renderer,press.get(),&src,&dst);
        SDL_SetRenderClipRect(renderer,nullptr);
        return;
    }
    if (tale.step==Tale::Scar || tale.step==Tale::Memory || tale.step==Tale::Hands ||
        (tale.step==Tale::Repeat && age>=1.35f)) {
        constexpr float cradle[]{44,194,119,269};
        const bool memory=tale.step==Tale::Memory || tale.step==Tale::Hands;
        const float center=tale.step==Tale::Memory?cradle[tale.station]:44.f;
        insert({0,896,320,128},memory?std::lerp(160.f,center,pan):150+20*pan,
               62,memory?1.15f+push:1+.16f*push);
        SDL_SetRenderClipRect(renderer,nullptr);
        return;
    }
    const bool lab=tale.inLab(), lift=tale.step>=Tale::Shaft && tale.step<=Tale::Descent;
    const bool core=tale.step>=Tale::Door && tale.step!=Tale::Silence;
    const float cam=lab?std::clamp(stops[tale.station]-160,0.f,512.f):core?512:0;
    const bool machine=lab && tale.station<Tale::generator;
    const bool close=tale.step==Tale::Revision || tale.step==Tale::Loop;
    // Pixelart MCP morgenhain-geschwister-26 / clash. Match the authored
    // contact at frame 8 to the current flower hero's actual weapon clip.
    static constexpr unsigned char rose[]{96,93,90,91,100,121,148,179,199,202,198,192,187,185,184,184};
    static constexpr unsigned char cloak[]{228,228,228,228,227,226,224,224,226,231,233,233,232,231,231,231};
    static constexpr unsigned char focus[]{160,158,156,155,156,161,170,182,194,203,207,208,208,207,206,206};
    static constexpr unsigned char height[]{0,0,0,0,1,2,3,2,0,0,0,0,0,0,0,0};
    const bool dash=tale.step==Tale::Clash || tale.step==Tale::Repeat || tale.step==Tale::Rattle;
    const auto at=[&](const auto& track) {
        const float frame=age<contact?age*8/contact:8+(age-contact)*10;
        return 255*DefeatShot::sample(track,frame);
    };
    const float zoom=dash?1.f+.42f*DefeatShot::sample(DefeatShot::pan,age*27):
                     close?1.32f+push*.44f:1.f+push*(machine?.16f:.08f);
    const float s=std::max(box.w/320,box.h/128)*zoom;
    const float aim=machine?stops[tale.station]+(trial.task==StoryTrial::Wire?48:0):
                      cam+(tale.step==Tale::Stomp?187.f:tale.step==Tale::Needle?143.f:160.f);
    const float center=dash?at(focus):std::lerp(cam+160,aim,pan);
    const float left=std::clamp(center-box.w/(2*s),0.f,
                                std::max(0.f,(lab || core?832.f:320.f)-box.w/s));
    const float top=std::clamp((close?54.f:dash?76.f:68.f)-box.h/(2*s),0.f,std::max(0.f,128-box.h/s));
    const auto point=[&](float x,float y) {
        return SDL_FPoint{std::round(box.x+(x-left)*s),std::round(box.y+(y-top)*s)};
    };
    const auto image=[&](SDL_FRect src,float x,float y) {
        const auto top=point(x,y);
        const SDL_FRect dst{top.x,top.y,std::round(src.w*s),std::round(src.h*s)};
        SDL_RenderTexture(renderer,art.get(),&src,&dst);
    };
    if (lab || core) {
        if (left<512) image({0,256,512,128},0,0);
        if (left+box.w/s>512) {
            image({0,384,320,128},512,0);
            image({0,float(512+32*(int(clock/.14f)%8)),32,32},656,35);
        }
    } else image({0,lift?128.f:tale.step==Tale::Silence?768.f:0.f,320,128},0,0);

    const bool group=lift || core || tale.ended();
    const float home=lab?stops[tale.station]-38:cam+(group?113.f:96.f);
    const float dashX=tale.step==Tale::Rattle?at(rose)+38:at(rose);
    const auto foot=dash?point(dashX,108-at(height)):point(home,108);
    const auto foe=dash?point(tale.step==Tale::Rattle?83:at(cloak),106):point(cam+(group?181.f:228.f),106);
    const auto rock=point(cam+(tale.step==Tale::Descent?238.f:266.f),107);
    const auto actor=[&](StrategySprites::Atlas& atlas,C::Kind kind,SDL_FPoint anchor,bool attacking) {
        C::Entity e;
        e.kind=kind;
        // The camp sheet stores the marshal only in its second faction.
        // This is a sprite selector even after he has joined the party.
        e.enemy=kind==C::DarkMarshal;
        StrategySprites::UnitMotion motion;
        motion.heading={(kind==C::Bee && tale.step!=Tale::Needle) || (kind==C::DarkMarshal && lift) ? 1.f:-1.f,0};
        if (kind==C::Guard) motion.look=TroopLook::Brummfels;
        // The wind-up follows the third pulse. The input releases the
        // attack, placing the strike at the peak of the hero's jump.
        const bool duel=tale.step==Tale::Order || tale.step==Tale::Stomp;
        const float impact=kind==C::Guard?SkeletonEncounter::stompContact:.5f;
        const float phase=duel?(trial.success>0?impact+(trial.success-.39f)/1.4f:
            std::clamp((trial.beatTime()-1.15f)/1.25f,0.f,1.f)*(impact-.39f/1.4f)):
            tale.step==Tale::Ray?.69f+age/1.4f:age/1.6f;
        if (attacking && phase>0 && phase<1.f) {
            motion.clip=StrategySprites::UnitClip::Attack;
            motion.phase=phase;
            motion.attackVariant=kind==C::DarkMarshal?3:0;
            motion.missed=!core;
            motion.attackTarget=core?point(672,51):SDL_FPoint{foot.x,foot.y-9*s};
        }
        if (kind!=C::Bee) CharacterAnimation::renderGroundShadow(renderer,anchor,kind==C::Guard?2*s:s);
        atlas.draw(renderer,e,anchor,s*2,{255,255,255,255},motion);
    };
    if (group) actor(golem,C::Guard,rock,tale.step==Tale::Stomp || tale.step==Tale::Circuit);
    if (!lab && tale.step>=Tale::Order)
        actor(marshal,C::DarkMarshal,foe,tale.step==Tale::Order || tale.step==Tale::Ray || tale.step==Tale::Signal);
    if (tale.step>=Tale::Needle && !lab)
        actor(bee,C::Bee,point(cam+(tale.step==Tale::Needle?201.f:tale.step==Tale::Descent?78.f:49.f),82),false);
    hero.render(renderer,foot.x-32*s,foot.y-58*s,2*s);
    if (shaft && tale.step==Tale::Descent) {
        const int frame=int(age/.07f)%12;
        const SDL_FRect src{52.f*(frame%4),16+160.f*(frame/4),52,128};
        const auto corner=point(0,0);
        const float width=std::round(52*s);
        for (bool right:{false,true}) {
            const SDL_FRect edge{right?box.x+box.w-width:box.x,corner.y,width,std::round(128*s)};
            SDL_RenderTextureRotated(renderer,shaft.get(),&src,&edge,0,nullptr,
                                     right?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
        }
    }
    if (dash)
        hero.renderImpact(renderer,foot,tale.step==Tale::Rattle?rock:foe,26,s);
    SDL_SetRenderClipRect(renderer,nullptr);
}

namespace {
struct Layout {
    float s;
    SDL_FRect prompt, toggle, panel, scene, text, close;
    float top,actionHeight;
    int bodyScale;
    Layout(int w,int h) {
        const auto hud=VillagePanel::layout(w,h);
        top=hud.dock().h+10;
        toggle=hud.chronicle();
        s=std::clamp(std::min(w/720.f,h/480.f),1.f,1.8f);
        const float pw=std::min(w-18.f,380*s);
        prompt={(w-pw)/2,h-44-47*s,pw,47*s};
        s=std::clamp(std::min(w/720.f,h/480.f),.76f,2.4f);
        // Reserve the same space across chapters, including long translations.
        // On narrow screens give the speaker and the controls separate lines.
        bodyScale=std::clamp(int(std::round(std::min(w/350.f,h/215.f))),2,7);
        const float header=w<640?46.f:37*s;
        actionHeight=std::max(44.f,45*s);
        const float padding=header+actionHeight+13*s;
        const int rows=w<360?6:w<440?5:w<540?4:3;
        const float height=std::min(h*.58f,std::max(166*s,padding+(rows*11-2)*bodyScale));
        // Keep the whole cast in the shot in portrait and on ultrawide monitors.
        const float stage=std::min(h-height,w*.4f);
        const float wide=std::min(float(w),3*stage);
        scene={std::floor((w-wide)/2),std::floor((h-height-stage)/2),wide,stage};
        panel={0,scene.y+stage,float(w),height};
        close={w-51*s,panel.y+6*s,40*s,32*s};
        const float inset=std::max(12*s,(w-760*s)/2);
        text={inset,panel.y+header,w-inset*2,height-padding};
    }
    SDL_FRect socket(int i,int cols) const {
        const float side=std::floor(std::min({55*s,scene.h*.34f,scene.w/(cols+3)}));
        const int row=i==-1?0:i==cols*2?(cols==3):i/cols;
        const int col=i==-1?-1:i==cols*2?cols:i%cols;
        return {std::round(scene.x+scene.w-(cols+1.35f-col)*side),
                std::round(scene.y+scene.h*.5f+(row-1)*side),side,side};
    }
    SDL_FRect action(int i,int count) const {
        const float width=std::min((panel.w-16*s)/count,count==1?524*s:310*s);
        return {(panel.w-width*count)/2+i*width+2*s,panel.y+panel.h-actionHeight-9*s,width-4*s,actionHeight};
    }
    SDL_FRect marker(SDL_FPoint foot,float zoom,bool enemy) const {
        const SDL_FRect icon{foot.x-12*s,foot.y-(enemy?59:84)*zoom-29*s,24*s,24*s};
        if (icon.y<=top || icon.y+icon.h>=prompt.y) return {};
        return icon;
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
    pulse.reset(FigureAnimations::load(renderer,"assets/story_beat.png"));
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
    memory->begin(*tale,legacyTale.has_value());
    reading=true;
    storyDismissed=false;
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
        if (reading) memory->begin(*tale,false);
    }
    storyDismissed=!reading && tale->step==Tale::Wake;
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
        if (goal.ready || !pulse || !SDL_PointInRectFloat(&point,&icon)) return false;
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
    auto& trial=memory->trial;
    const auto task=trial.task;
    const bool brake=task==StoryTrial::Brake,wire=task==StoryTrial::Wire,tape=task==StoryTrial::Tape;
    const auto line=dialogue(*tale,legacyTale.has_value());
    const int count=wire?2*trial.columns:tape?4:line.second?2:1;
    const Layout layout(w,h);
    const auto close=[&] {
        if (trial.success>0) respond(0);
        reading=false;
        storyDismissed=true;
    };
    const auto choose=[&](int i) {
        if (trial.success>0) return;
        if (task==StoryTrial::Choice || task==StoryTrial::Film || (task==StoryTrial::Knock && i==1))
            respond(i);
        else trial.act(i);
    };
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST || event.type==SDL_EVENT_FINGER_CANCELED) {
        trial.holding=false;
        if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) storySaveFailed=!saveVillage();
    } else if (key) {
        const auto code=event.key.scancode;
        if (code==SDL_SCANCODE_ESCAPE) close();
        else if (enter || code==SDL_SCANCODE_SPACE) {
            if (brake) trial.press();
            else choose(trial.cursor);
        } else if (code==SDL_SCANCODE_LEFT || code==SDL_SCANCODE_RIGHT)
            trial.cursor=(trial.cursor+count+(code==SDL_SCANCODE_LEFT?-1:1))%count;
        else if (wire && (code==SDL_SCANCODE_UP || code==SDL_SCANCODE_DOWN))
            trial.cursor=(trial.cursor+trial.columns)%count;
        else if (tape && code>=SDL_SCANCODE_1 && code<=SDL_SCANCODE_4) choose(code-SDL_SCANCODE_1);
    } else if (brake && event.type==SDL_EVENT_KEY_UP) {
        const auto code=event.key.scancode;
        if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER || code==SDL_SCANCODE_SPACE) choose(0);
    } else {
        SDL_FPoint point;
        const bool hover=event.type==SDL_EVENT_MOUSE_MOTION;
        const bool down=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_FINGER_DOWN;
        if (hover) point={event.motion.x,event.motion.y};
        else if ((event.type==SDL_EVENT_MOUSE_BUTTON_UP || event.type==SDL_EVENT_MOUSE_BUTTON_DOWN) &&
                 event.button.button==SDL_BUTTON_LEFT) point={event.button.x,event.button.y};
        else if (event.type==SDL_EVENT_FINGER_UP || event.type==SDL_EVENT_FINGER_DOWN)
            point={event.tfinger.x*w,event.tfinger.y*h};
        else return true;
        if (!hover && !down && SDL_PointInRectFloat(&point,&layout.close)) close();
        else if (brake && !hover && !down) choose(0);
        else for (int i=0;i<count;++i) {
            const auto button=wire?layout.socket(i,trial.columns):layout.action(i,count);
            if (!SDL_PointInRectFloat(&point,&button)) continue;
            trial.cursor=i;
            if (down && brake) trial.press();
            else if (!down && !hover) choose(i);
            break;
        }
    }
    return true;
}

// The surface shots borrow this village's light, weather and actual buildings.
// The simulation and the player's free camera stay at the encounter checkpoint.
void TileScene::filmVillage(int w,int h,SDL_FRect stage) {
    const auto prior=camera;
    const auto subject=projectFoot(tale->ended() || tale->step==Tale::Gate ? houses[0] : objective().foot);
    const auto start=projectFoot(player->getFootPosition());
    const float age=memory->trial.age;
    const bool pull=tale->ended() || tale->step==Tale::Valley;
    const bool radio=tale->step==Tale::Flood;
    const float pan=DefeatShot::sample(DefeatShot::pan,age*7);
    const float zoom=DefeatShot::sample(DefeatShot::zoom,age*8);
    const float k=std::min(w/740.f,stage.h/315.f);
    camera.zoom=std::clamp(k*std::lerp(1.1f,2.4f,radio?1.f:pull?1-zoom:zoom),.6f,Camera::maxZoom);
    const float travel=tale->step==Tale::Wake?.6f*pan+.4f:1;
    const auto hall=projectFoot(houses[0]);
    const float sweep=radio?pan:tale->step==Tale::Valley?1.f:0.f;
    const float x=std::lerp(start.x,subject.x,travel),y=std::lerp(start.y-22,subject.y-31,travel);
    camera.offsetX=w*.5f-std::lerp(x,hall.x,sweep)*camera.zoom;
    camera.offsetY=stage.y+stage.h*.53f-std::lerp(y,hall.y-31,sweep)*camera.zoom;
    MapViewport{w,h}.limitVillage(camera,tileModel);
    renderVillage(w,h);
    camera=prior;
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
        const int size=std::max(2,int(std::round(2*s)));
        Text font(size,color,1,renderer,Text::Reading);
        const auto center=[&](const std::string& row,float y) {
            font.drawText(box.x+(box.w-font.measureTextWidth(row))/2,y-font.labelHeight(row)/2.f,row,false);
        };
        const float mid=box.y+box.h/2;
        if (box.h>=20*size && font.measureTextWidth(value)>box.w-12) {
            // Prefer two roughly equal lines for short instructions.
            auto rows=font.wrap(value,box.w-12);
            if (rows.size()==2) {
                const auto split=rows[0].rfind(' ');
                if (split!=std::string::npos) {
                    const auto tail=rows[0].substr(split+1)+" "+rows[1];
                    if (font.measureTextWidth(tail)<font.measureTextWidth(rows[0]))
                        rows={rows[0].substr(0,split),tail};
                }
            }
            if (rows.size()==2 && font.measureTextWidth(rows[0])<=box.w-12 &&
                font.measureTextWidth(rows[1])<=box.w-12) {
                center(rows[0],mid-5*size);
                center(rows[1],mid+5*size);
                return;
            }
        }
        font.fitLabel(value,box.w-8,box.h-2,size);
        center(value,mid);
    };
    const auto signal=[&](SDL_FRect dst,int frame) {
        const SDL_FRect src{float(frame%3*96),float(frame/3*32),32,32};
        if (pulse) SDL_RenderTexture(renderer,pulse.get(),&src,&dst);
    };
    if (!reading) {
        const auto box=panel.menuOpen ? layout.toggle : layout.prompt;
        button(box,SDL_PointInRectFloat(&pointer,&box));
        const float side=std::min(32*s,box.h-6);
        const SDL_FRect icon{box.x+6,box.y+(box.h-side)/2,side,side};
        if (panel.menuOpen && book) SDL_RenderTexture(renderer,book.get(),nullptr,&icon);
        else signal(icon,int(storyClock*10)%8);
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
        std::string text=goal.ready ? i18n::format("FORTSETZEN   /   {0}",{i18n::tr(names[goal.place])}) :
            i18n::tr(objectives[goal.place]);
        if (!skeleton.remainingPlayerHealth()) text=i18n::tr("WARTE AUF DEN HELDEN");
        if (tale && tale->ended()) text=i18n::tr("ZUM EPILOG");
        const std::string hint=storySaveFailed?i18n::tr("SPEICHERN FEHLGESCHLAGEN"):
            !goal.ready && goal.enemy()?i18n::tr("ZIEL ANZEIGEN"):
            tale && tale->exploring()?i18n::format("WERK NULL   /   {0} VON 4",{std::to_string(tale->found())}):i18n::tr("DER VIERTE SCHLAG");
        label(hint,{box.x+side+8,box.y+3,box.w-side-16,box.h*.43f},gold);
        label(text,{box.x+side+8,box.y+box.h*.44f,box.w-side-16,box.h*.44f},ivory);
        if (!goal.ready) {
            const auto marker=layout.marker(workerFoot(goal.foot),camera.zoom,goal.enemy());
            if (marker.w>0) signal(marker,int(storyClock*10)%8);
        }
        return;
    }
    const auto line=dialogue(*tale,legacyTale.has_value());
    const SDL_FRect src{0,73,32,32};
    if (tale->step==Tale::Wake || tale->step==Tale::Watch || tale->step==Tale::Flood ||
        tale->step==Tale::Valley || tale->step==Tale::Gate || tale->step==Tale::Beacon)
        filmVillage(w,h,layout.scene);
    else {
        SDL_SetRenderDrawColor(renderer,10,14,28,255);
        SDL_RenderClear(renderer);
        memory->draw(layout.scene,*tale);
    }
    SDL_RenderTexture9Grid(renderer,storyFrame.get(),&src,4,4,4,5,s,&layout.panel);
    const auto& control=memory->trial;
    std::string heading;
    if (control.task==StoryTrial::Tape) {
        heading+=control.error>0?i18n::tr("   /   NOCH EINMAL"):
            control.age-control.started<StoryTrial::playback?i18n::tr("   /   MERKE DIE FOLGE"):
            i18n::format("   /   RUECKWAERTS   {0} VON 4",{std::to_string(control.answered)});
    }
    if (control.task==StoryTrial::Knock) heading+=i18n::tr("   /   LEERTASTE ODER TIPPEN");
    if (control.task==StoryTrial::Brake) heading+=i18n::tr("   /   BEI VIER HERZEN LOSLASSEN");
    if (control.task==StoryTrial::Wire) heading+=i18n::tr("   /   PFEILE UND ENTER ODER TIPPEN");
    if (tale->step==Tale::Truce || tale->step==Tale::Brother) heading+=i18n::tr("   /   BUENDNIS GESCHLOSSEN");
    const std::string speaker=storySaveFailed?i18n::tr("SPEICHERN FEHLGESCHLAGEN"):i18n::tr(line.voice);
    const float titleWidth=layout.panel.w-61*s;
    if (w<640 && !heading.empty()) {
        label(speaker,{8*s,layout.panel.y+4,titleWidth,19},mint);
        label(heading.substr(heading.find_last_of('/')+1),{8*s,layout.panel.y+23,titleWidth,19},gold);
    } else label(speaker+heading,{8*s,layout.panel.y+6*s,titleWidth,30*s},mint);
    button(layout.close,false);
    label("X",layout.close,ivory);
    Text font(layout.bodyScale,ivory,1,renderer,Text::Reading);
    const std::string words=i18n::tr(line.words);
    auto lines=font.wrap(words,layout.text.w);
    const auto blockHeight=[&] { return (11*int(lines.size())-2)*font.getScale(); };
    while (font.getScale()>1 && blockHeight()>layout.text.h+.01f) {
        font.setScale(font.getScale()-1);
        lines=font.wrap(words,layout.text.w);
    }
    float y=layout.text.y+(layout.text.h-blockHeight())*.5f;
    for (const auto& row:lines) {
        font.drawText((w-font.measureTextWidth(row))/2,y,row,false);
        y+=11*font.getScale();
    }
    const auto& trial=memory->trial;
    const auto mode=trial.task;
    const bool ready=trial.success>0;
    const auto glow=[&](SDL_FRect box,int index,bool on) {
        const float side=std::min(box.h-5*s,box.w*.22f);
        const SDL_FRect dst{box.x+7*s+(side+2*s)*index,box.y+(box.h-side)/2,side,side};
        signal(dst,on?3:0);
    };
    if (mode==StoryTrial::Wire) {
        const int n=2*trial.columns;
        auto start=layout.socket(-1,trial.columns),end=layout.socket(n,trial.columns);
        const SDL_FRect plate{start.x-7*s,start.y-7*s,end.x+end.w-start.x+14*s,2*start.h+14*s};
        SDL_RenderTexture9Grid(renderer,storyFrame.get(),&src,4,4,4,5,s,&plate);
        signal(start,int(trial.age*10)%8);
        signal(end,ready?3:0);
        const unsigned power=trial.powered();
        for (int i=0;i<n;++i) {
            const auto part=layout.socket(i,trial.columns);
            if (i==trial.cursor) button(part,true);
            const SDL_FRect tile{power&(1u<<i)?64.f:32.f,0,32,32};
            if (pulse) SDL_RenderTextureRotated(renderer,pulse.get(),&tile,&part,
                                                90.0*trial.turns[i],nullptr,SDL_FLIP_NONE);
        }
        label(ready?i18n::tr("VERBUNDEN"):i18n::tr("VERBINDE DIE HERZEN DURCH ALLE TEILE"),
              layout.action(0,1),ready?mint:gold);
    } else if (mode==StoryTrial::Tape) {
        const bool showing=trial.age-trial.started<StoryTrial::playback;
        for (int i=0;i<4;++i) {
            auto box=layout.action(i,4);
            const bool on=showing?trial.light()==i:ready;
            button(box,on || (!showing && i==trial.cursor));
            glow(box,0,on);
            label(std::to_string(i+1),box,on?mint:ivory);
        }
    } else if (mode==StoryTrial::Knock || mode==StoryTrial::Brake) {
        const int count=line.second?2:1;
        auto action=layout.action(0,count);
        const bool brake=mode==StoryTrial::Brake;
        const int light=trial.light();
        button(action,trial.cursor==0);
        // Keep the four sockets in view even on a narrow phone.
        const float size=std::min((action.w-12*s)/8,action.h-7*s);
        for (int i=0;i<4;++i) {
            const bool lit=ready || light==i || (brake && i<light);
            signal({action.x+5*s+i*size,action.y+(action.h-size)/2,size,size},lit?3:0);
        }
        action.x+=size*4+7*s;
        action.w-=size*4+12*s;
        const char* text=ready?i18n::tr("GESCHAFFT"):trial.error>0?i18n::tr("NOCHMAL"):
            brake?(light==3?i18n::tr("LOSLASSEN"):i18n::tr("HALTEN")):
            light==3?(tale->step==Tale::Order?i18n::tr("SPRINGEN"):i18n::tr("JETZT")):
            i18n::tr("BEIM 4. SCHLAG");
        label(text,action,light==3?mint:gold);
        if (count==2) {
            const auto second=layout.action(1,2);
            button(second,trial.cursor==1);
            label(i18n::tr(line.second),second,trial.cursor==1?gold:ivory);
        }
    } else if (mode==StoryTrial::Choice) {
        for (int i=0;i<2;++i) {
            const auto option=layout.action(i,2);
            button(option,trial.cursor==i);
            label(i18n::tr(i?line.second:line.first),option,trial.cursor==i?gold:ivory);
        }
    } else {
        const auto next=layout.action(0,1);
        label(i18n::tr("WEITER   /   ENTER"),next,gold);
    }
}
