#include "tutorial.h"
#include "game/i18n/language.h"
#include "game/view/upgrade_menu.h"
#include "game/view/world_renderer.h"
#include <limits>
#include <sstream>

namespace {
constexpr SDL_Color gold{255,201,88,255}, paper{255,244,218,255}, mint{119,228,190,255};
constexpr SDL_Color ink{22,28,47,255};

SDL_FRect around(SDL_FPoint p, float w, float h) {
    return {p.x-w/2,p.y-h/2,w,h};
}

SDL_FPoint center(SDL_FRect box) {
    return {box.x+box.w/2,box.y+box.h/2};
}

void fill(SDL_Renderer* renderer, SDL_FRect rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
    SDL_RenderFillRect(renderer,&rect);
}

void brackets(SDL_Renderer* renderer, SDL_FRect box, float size) {
    const float arm=std::min({size*5,box.w/3,box.h/3});
    for (bool right : {false,true}) for (bool bottom : {false,true}) {
        const float x=right ? box.x+box.w-size : box.x;
        const float y=bottom ? box.y+box.h-size : box.y;
        for (float pad : {1.f,0.f}) {
            const auto color=pad ? ink : gold;
            fill(renderer,{x-pad,y-(bottom?arm-size:0)-pad,size+2*pad,arm+2*pad},color);
            fill(renderer,{x-(right?arm-size:0)-pad,y-pad,arm+2*pad,size+2*pad},color);
        }
    }
}
} // namespace

Tutorial::Tutorial(SDL_Renderer* r, const WorldModel& world, Camera start, const GameSettings& settings)
    : renderer(r), village(r,preview,Selection{}), mapStart(start), from(start) {
    const auto key=[&](GameSettings::Shortcut action) {
        return std::string(GameSettings::keyName(settings.shortcuts[action]));
    };
    std::string cameraKeys;
    for (auto code:settings.camera) cameraKeys+=GameSettings::keyName(code);
    lessons=std::to_array<Lesson>({
        {i18n::tr("Deine Weltkarte"), i18n::tr("Klicke auf die Karte, um ein Gebiet zu betreten."),
         i18n::tr("Diese Tour zeigt ein Beispieldorf. Dein Spielstand bleibt unberuehrt.")},
        {i18n::tr("Drei Doerfer"), i18n::tr("Gruen zeigt deine Leute, Rot die Gegner und Gold anrueckende Angreifer."),
         i18n::tr("Klicke in der Uebersicht auf HEIMAT, um ins Dorf zu zoomen.")},
        {i18n::tr("Dein Rathaus"), i18n::format("Bewege die Kamera mit {0} und zoome mit dem Mausrad.",{cameraKeys}),
         i18n::tr("Die gruene Fahne bringt dich jederzeit zurueck zum Rathaus.")},
        {i18n::tr("Das Dorfmenue"), i18n::tr("Hier findest du Kaserne, Bau, Dorf und Handel."),
         i18n::format("UEBERSICHT oder {0} zeigt alle drei Doerfer. WELTKARTE bringt dich zurueck.",{key(GameSettings::Map)})},
        {i18n::tr("Der Blumenheld"), i18n::tr("Mit den Pfeiltasten laeufst du, mit der Leertaste springst du."),
         i18n::tr("Im Wasser schwimmst du. Nutze Treppen, um Hoehen zu wechseln.")},
        {i18n::tr("Truppen befehligen"), i18n::tr("Klicke auf eine Figur. Ist sie verdeckt, klicke auf das Auge."),
         i18n::tr("Ziehe einen Rahmen um mehrere. Ein Bodenklick bewegt die Gruppe mit den Ringen.")},
        {i18n::tr("Erz aus der Mine"), i18n::tr("Oben siehst du deinen Vorrat und darunter das Erz pro Sekunde."),
         i18n::tr("Davon bezahlst du Gebaeude, Verstaerkung und Ausbauten.")},
        {i18n::tr("Bis ins Erzlager"), i18n::tr("Neue Minen bekommen ein Gleis zum Lager und eine eigene Lore."),
         i18n::tr("An Weichen warten die Loren aufeinander. Dein Ertrag bleibt gleich.")},
        {i18n::tr("Gebaeude ausbauen"), i18n::tr("Fahre mit der Maus aufs Lager. INFO zeigt Details, AUSBAU baut es aus."),
         i18n::format("DORF oder {0} zeigt Leben und Stufen aller Gebaeude. Das Limit ist 20.",{key(GameSettings::Village)})},
        {i18n::tr("Die Kaserne"), i18n::format("Oeffne mit {0} die Kaserne. Waehle eine Figur und dann AUFWERTEN.",{key(GameSettings::Barracks)}),
         i18n::tr("Die hoechste Stufe ist 3. Gefallene Truppen ersetzt du mit Erz.")},
        {i18n::tr("Platz zum Bauen"), i18n::format("Oeffne BAUEN mit {0}. Waehle ein Gebaeude und dann einen freien Platz.",{key(GameSettings::Build)}),
         i18n::tr("Halte Gleise, Handelswege und Treppen frei.")},
        {i18n::tr("Die Bauhuette"), i18n::tr("Mit der Huette kommen zwei Bauarbeiter ins Dorf."),
         i18n::tr("Waehle einen aus und schicke ihn wie eine Truppe zu seinem Einsatzort.")},
        {i18n::tr("Nachtschicht"), i18n::tr("Steht ein Baum im Weg, klicke mit dem Bauarbeiter auf den Stamm."),
         i18n::tr("Nachts leuchtet seine Lampe. Nach drei Hieben bekommst du Holz.")},
        {i18n::tr("Verteidigung"), i18n::tr("Tuerme feuern selbst. Mauern halten Angreifer auf."),
         i18n::tr("Waehle einen Bauarbeiter und klicke zur Reparatur auf Rathaus, Mauer oder Turm.")},
        {i18n::tr("Auf zur Muehle"), i18n::tr("Der Haendler tauscht 6 Erz gegen 4 Korn. 30 Erz behaelt dein Dorf in Reserve."),
         i18n::format("Unter HANDEL oder mit {0} kannst du ihm folgen und Routen pausieren.",{key(GameSettings::Trade)})},
        {i18n::tr("Vom Hof zum Markt"), i18n::tr("Sobald du 8 Korn und 35 Erz hast, waehle unten AUSBAU MARKT."),
         i18n::tr("Dadurch oeffnet sich der Weg zum Saegewerk.")},
        {i18n::tr("Angriff auf den Turm"), i18n::tr("Waehle deine Truppen und klicke den feindlichen Turm an."),
         i18n::tr("Steht jemand davor, gib den Angriffsbefehl per Rechtsklick.")},
        {i18n::tr("Der dunkle Marschall"), i18n::tr("Die violette Fahne fuehrt zum Marschall. Seine Kaserne ersetzt gefallene Wachen."),
         i18n::tr("Zerstoere sein Erzlager, um den Nachschub zu stoppen.")},
        {i18n::tr("Brummfels"), i18n::tr("Die orange Fahne fuehrt zu Brummfels. Geh auf Abstand, wenn er den Fuss hebt."),
         i18n::tr("Besiegte Anfuehrer kehren nicht zurueck.")},
        {i18n::tr("Die letzte Schlacht"), i18n::tr("Faellt dein Rathaus, entscheidet die Lage ueber das Schicksal des Helden."),
         i18n::tr("NEU BEGINNEN sichert den alten Stand und startet nur dieses Gebiet neu.")},
        {i18n::tr("Der vierte Schlag"), i18n::tr("Im Dorfmenue schaltest du die Geschichte ein und aus."),
         i18n::tr("Folge dem Herz zum Rathaus. Antworte beim vierten Schlag mit Leertaste oder Tippen.")},
        {i18n::tr("Du bist bereit"), i18n::tr("FERTIG bringt dich zurueck. Waehle auf der Weltkarte ein Gebiet."),
         i18n::tr("Mit DORFMENUE und WELTKARTE verlaesst du das Dorf wieder.")}
    });
    prepareWorksite();
    village.loadStoryArt();
    village.camera=start;
    const auto& selection=world.getSelection();
    if (selection.active) {
        mapPoint={selection.x+PIXEL_SIZE*.5f,selection.y+PIXEL_SIZE*.5f};
        return;
    }
    int w,h;
    SDL_GetRenderOutputSize(r,&w,&h);
    const auto p=start.screenToWorld(w/2,h/2);
    // Find a nearby land pixel without modifying the player's selection.
    float best=std::numeric_limits<float>::max();
    for (int y=PIXEL_SIZE/2;y<MAP_HEIGHT;y+=PIXEL_SIZE) for (int x=PIXEL_SIZE/2;x<MAP_WIDTH;x+=PIXEL_SIZE) {
        const float dx=static_cast<float>(x-p.x), dy=static_cast<float>(y-p.y);
        if (dx*dx+dy*dy<best && world.getWaterKindAt(float(x),float(y))==WorldModel::WaterKind::None) {
            best=dx*dx+dy*dy;
            mapPoint={static_cast<float>(x),static_cast<float>(y)};
        }
    }
}

Tutorial::Layout Tutorial::layout(int width, int height) const {
    const auto hud=VillagePanel::layout(width,height);
    const float top=stop==Map || stop==Overview ? 0.f : hud.menu().y+hud.menu().h+6;
    const int font=std::clamp(std::min(width/310,height/230),height>=360 ? 2 : 1,4);
    const float s=static_cast<float>(font);
    const float gap=3*s;
    const float w=std::min(width-2*gap,376*s);
    const float buttonH=std::max(32.f,16*s);
    Layout ui{};
    const Text text(font,paper,1,renderer);
    for (auto rest : {lessons[stop].first,lessons[stop].second}) {
        while (text.measureTextWidth(rest)>w-14*s) {
            auto cut=rest.rfind(' ');
            while (cut!=std::string::npos && text.measureTextWidth(rest.substr(0,cut))>w-14*s)
                cut=rest.rfind(' ',cut-1);
            if (cut==std::string::npos) break;
            ui.lines.push_back(rest.substr(0,cut));
            rest.erase(0,cut+1);
        }
        ui.lines.push_back(rest);
    }
    const float h=buttonH+(33+9.f*ui.lines.size())*s;
    const SDL_FRect card{std::floor((width-w)/2),height-h-gap,w,h};
    const float step=(w-3*gap)/3;
    ui.card=card;
    ui.top=top;
    ui.font=font;
    for (int i=0;i<3;++i)
        ui.buttons[i]={card.x+2*gap+i*step,card.y+h-buttonH-2*gap,step-gap,buttonH};
    ui.buttons[Close]={card.x+w-buttonH-gap,card.y+gap,buttonH,buttonH};
    return ui;
}

void Tutorial::prepareWorksite() {
    // The unsaved village always uses the same seed. Set the example hut
    // on the clearing at the east treeline, away from the starting tracks.
    const auto home=village.houses[0];
    const SDL_FPoint hut{home.x+192,home.y-128};
    auto& site=village.bases.buildings.emplace_back(StrategyCampaign::BuilderHut,hut,false,0);
    village.registerBuilding(site);
    village.upgrades.addSite(site);
    // The woodland edge moves with the clearing. Test the actual axe approach
    // without starting the demonstration before the player reaches this lesson.
    auto& terrain=village.tileModel;
    const auto tile=TileModel::worldToTile(hut.x,hut.y);
    float best=std::numeric_limits<float>::max();
    for (int y=int(tile.y)-12;y<=int(tile.y)+12;++y) {
        for (int x=int(tile.x)-12;x<=int(tile.x)+12;++x) {
            const auto candidate=terrain.tree(y*TILE_SIZE+x);
            if (!candidate) continue;
            const float distance=std::hypot(candidate->foot.x-hut.x,candidate->foot.y-hut.y);
            if (distance>=best) continue;
            auto worker=village.builders.front();
            if (!worker.fell(candidate->id,terrain)) continue;
            best=distance;
            tree=candidate;
        }
    }
}

void Tutorial::go(Stop page) {
    if (stop==Wood && tree) {
        // Rewind the example even when the user jumps back mid-swing.
        village.dayCycle=daytime;
        village.builders.front()=VillageBuilder(VillageUpgrades::foundingSites,village.bases.buildings.back().foot,false);
        std::istringstream untouched;
        village.tileModel.readTrees(untouched);
        village.noticeTime=0;
        const auto p=village.projectFoot(tree->foot);
        village.tileRenderer.invalidateFoliage({p.x-36,p.y-58,72,72});
    }
    from=village.camera;
    if (page==Map) from=mapStart;
    else if (stop==Map) {
        int w,h;
        SDL_GetRenderOutputSize(renderer,&w,&h);
        const auto home=village.projectFoot(village.houses[0]);
        const float z=std::min(w/550.f,h/480.f);
        from={z,w*.5f-home.x*z,h*.38f-home.y*z};
    }
    stop=page;
    elapsed=0;
    pressed=None;
    finger.reset();
    village.selected.clear();
    if (stop==Hero || stop==Squad) village.selected.insert(0);
    if (stop==Squad) {
        const auto hero=village.player->getFootPosition();
        for (std::size_t i=0;i<village.defenders.size();++i) {
            const auto foot=village.defenders[i].position;
            if (std::hypot(foot.x-hero.x,foot.y-hero.y)<135) village.selected.insert(i+1);
        }
    }
    village.hovered.reset();
    village.pointer={-1,-1};
    village.panel.close();
    village.panel.menuOpen=stop==Menu || stop==Story || stop==Ready;
    village.panel.building=stop==Build;
    village.panel.trading=stop==Trade || stop==Market;
    if (stop==Hut || stop==Wood) village.selected.insert(village.firstBuilder());
    if (stop==Wood && tree) {
        daytime=village.dayCycle;
        village.dayCycle.advance(DayCycle::period-village.dayCycle.secondsOfDay());
        village.builders.front().fell(tree->id,village.tileModel);
    }
    if (stop==Trade) {
        // Even when skipping straight here, show the first real trading trip.
        for (int i=0;i<20 && !village.supplies.economy().trade().merchant(0).away();++i)
            village.supplies.update(1,village.bases,village.skeleton);
    }
}

bool Tutorial::act(Action action) {
    if (action==Close || (action==Next && stop==Ready)) return true;
    if (action==Back && stop!=Map) go(static_cast<Stop>(stop-1));
    if (action==Next) go(static_cast<Stop>(stop+1));
    if (action==Play) {
        if (stop==Ready) {
            paused=false;
            go(Map);
        } else paused=!paused;
    }
    return false;
}

bool Tutorial::handleEvent(const SDL_Event& event) {
    if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
        pressed=None;
        finger.reset();
        paused=true;
    }
    if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        switch (event.key.scancode) {
            case SDL_SCANCODE_ESCAPE: return true;
            case SDL_SCANCODE_LEFT: return act(Back);
            case SDL_SCANCODE_RIGHT:
            case SDL_SCANCODE_RETURN: return act(Next);
            case SDL_SCANCODE_SPACE: return act(Play);
            default: break;
        }
    }
    const bool mouse=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_UP;
    const bool touch=event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_UP ||
                     event.type==SDL_EVENT_FINGER_CANCELED;
    if (!mouse && !touch) return false;
    if (mouse && (event.button.which==SDL_TOUCH_MOUSEID || event.button.button!=SDL_BUTTON_LEFT || finger))
        return false;
    if (touch && finger && event.tfinger.fingerID!=*finger) return false;
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    const auto ui=layout(w,h);
    const SDL_FPoint point=mouse ? SDL_FPoint{event.button.x,event.button.y}
                                 : SDL_FPoint{event.tfinger.x*w,event.tfinger.y*h};
    Action hit=None;
    for (auto action : {Back,Play,Next,Close})
        if (SDL_PointInRectFloat(&point,&ui.buttons[action])) hit=action;
    if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_FINGER_DOWN) {
        if (pressed==None && hit!=None) {
            pressed=hit;
            if (touch) finger=event.tfinger.fingerID;
        }
    } else if (touch==finger.has_value()) {
        const bool click=hit!=None && pressed==hit && event.type!=SDL_EVENT_FINGER_CANCELED;
        pressed=None;
        finger.reset();
        if (click) return act(hit);
    }
    return false;
}

void Tutorial::update(double dt, WorldRenderer& world) {
    const double tick=std::clamp(dt,0.,.25);
    if (!paused && pressed==None) {
        if (stop==Hero && elapsed<4 && elapsed+tick>=4) village.player->jump();
        if (stop==Map) world.update(tick);
        else village.updateVillage(tick);
        elapsed+=tick;
        if (elapsed+1e-7>=duration && stop!=Ready) {
            const double remainder=std::max(0.,elapsed-duration);
            go(static_cast<Stop>(stop+1));
            elapsed=remainder;
        }
    } else if (elapsed<travel) {
        // A paused tour still settles on a manually selected subject.
        elapsed=std::min(travel,elapsed+tick);
    }
}

Tutorial::Focus Tutorial::focus(const VillagePanel::Layout& hud) {
    using C=StrategyCampaign;
    const auto fixed=[](SDL_FRect box,SDL_FRect tab={}) { return Focus{box,box,tab}; };
    if (stop==Map) return {around(mapPoint,15,15),around(mapPoint,215,95),{}};
    const auto home=village.projectFoot(village.houses[0]);
    const auto overview=around({home.x,home.y+34},315,345);
    const auto& economy=village.supplies.economy();
    switch (stop) {
        case Hero: {
            const auto foot=village.player->getVisualFootPosition();
            auto bounds=CharacterAnimation::heroBounds(foot,1);
            const auto frame=around({foot.x,foot.y-32},60,80);
            bounds.y-=village.player->getJumpHeight();
            return {bounds,frame,{}};
        }
        case Squad: {
            auto group=CharacterAnimation::heroBounds(village.player->getVisualFootPosition(),1);
            for (std::size_t i=0;i<village.bases.allies.size();++i) {
                if (!village.selected.contains(i+1)) continue;
                const auto foot=village.projectFoot(village.defenders[i].position);
                const auto bounds=village.campArt.spriteBounds(village.bases.allies[i].kind,false,foot,2);
                SDL_GetRectUnionFloat(&group,&bounds,&group);
            }
            return fixed(group,hud.selection());
        }
        case Overview: {
            auto frame=around(home,180,210);
            for (const auto& building:village.bases.buildings) {
                auto bounds=around(village.projectFoot(building.foot),140,210);
                SDL_GetRectUnionFloat(&frame,&bounds,&frame);
            }
            return {{},frame,{}};
        }
        case Menu: return {{},overview,hud.overview()};
        case Story: return {{},overview,hud.chronicle()};
        case Ready: return {{},overview,hud.world()};
        case Build: return {{},overview,hud.option(3)};
        case Market: return {{},overview,hud.upgrade()};
        case Wood:
            if (tree) {
                const auto foot=village.projectFoot(tree->foot);
                const auto worker=village.projectFoot(village.builders.front().position);
                const auto box=around({worker.x,worker.y-18},36,43);
                const auto target=around({foot.x,foot.y-18},44,44);
                SDL_FRect frame;
                SDL_GetRectUnionFloat(&box,&target,&frame);
                const bool done=village.tileModel.felled(tree->id);
                frame.y-=11;
                frame.h+=15;
                return {done ? SDL_FRect{} : target,frame,hud.selection()};
            }
            [[fallthrough]];
        case Home:
        case Defeat:
        case Mine:
        case Depot:
        case Defense:
        case Tower:
        case Barracks:
        case Hut: {
            C::Kind kind=C::Hall;
            auto tab=hud.village(0);
            if (stop==Mine) { kind=C::Mine; tab=hud.stock(); }
            if (stop==Depot) { kind=C::Depot; tab=hud.menu(); }
            if (stop==Barracks) { kind=C::Workshop; tab=hud.menu(); }
            if (stop==Hut || stop==Wood) { kind=C::BuilderHut; tab=hud.selection(); }
            if (stop==Defense) kind=C::Tower;
            if (stop==Tower) { kind=C::Tower; tab=hud.village(1); }
            for (const auto& building : village.bases.buildings) {
                if (building.base!=(stop==Tower ? 1 : 0) || building.kind!=kind) continue;
                const auto foot=village.projectFoot(building.foot);
                const auto box=village.campArt.spriteBounds(kind,building.enemy,foot,2);
                auto frame=box;
                if (kind==C::BuilderHut) frame.h+=30;
                if (stop==Depot) { frame.y-=30; frame.h+=30; }
                return {box,frame,tab};
            }
            break;
        }
        case Track:
            if (!village.rails.empty()) {
                const auto& rail=village.rails.front();
                const auto cart=rail.pose(economy.cart(0));
                if (cart.cell<0) break;
                const auto a=rail.pose({0,0}).point, b=rail.pose({1,0}).point;
                const auto frame=around({(a.x+b.x)/2,(a.y+b.y)/2+16},std::abs(a.x-b.x)+56,105);
                return {around({cart.point.x,cart.point.y-7},34,31),frame,hud.stock()};
            }
            break;
        case Trade: {
            const auto& road=village.roads[0];
            if (road.path.points.empty()) break;
            const auto foot=village.projectFoot(road.at(economy.trade().merchant(0).distance()));
            const auto box=around({foot.x,foot.y-21},46,53);
            return fixed(box,hud.menu());
        }
        case Marshal:
        case Golem:
            for (const auto& foe : village.skeleton.fighters()) {
                if (stop==Golem ? !foe.isGolem() : foe.kind!=C::DarkMarshal) continue;
                const auto foot=village.projectFoot(foe.position);
                return fixed(village.campArt.spriteBounds(foe.kind,true,foot,2,foe.look),hud.village(foe.base));
            }
            break;
        default: break;
    }
    return {{},overview,hud.village(0)};
}

void Tutorial::render(WorldRenderer& world) {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (w<=0 || h<=0) return;
    const auto ui=layout(w,h);
    const bool expanded=village.panel.menuOpen || stop==Build || stop==Market;
    const int panelHeight=expanded ? std::max(180,int(ui.card.y)-8) : h;
    auto target=focus(VillagePanel::layout(w,panelHeight));
    const float room=std::max(40.f,ui.card.y-ui.top);
    const SDL_FPoint anchor{w*.5f,ui.top+room*.5f};
    const SDL_FPoint start{(anchor.x-from.offsetX)/from.zoom,(anchor.y-from.offsetY)/from.zoom};
    const auto end=center(target.frame);
    const float zoom=std::min({(w*.82f)/target.frame.w,(room*.72f)/target.frame.h,5.f});
    const float t=static_cast<float>(std::min(1.,elapsed/travel));
    const float u=t*t*(3-2*t);
    // Interpolate the visible span so that longer trips pull back before zooming in again.
    const float span=std::max(std::abs(end.x-start.x)/w,std::abs(end.y-start.y)/room);
    auto& camera=village.camera;
    camera.zoom=1/std::max(.08f,std::lerp(1/from.zoom,1/zoom,u)+2*u*(1-u)*span);
    camera.offsetX=anchor.x-std::lerp(start.x,end.x,u)*camera.zoom;
    camera.offsetY=anchor.y-std::lerp(start.y,end.y,u)*camera.zoom;

    if (stop==Map) world.render(camera.zoom,camera.offsetX,camera.offsetY);
    else {
        village.renderVillage(w,h);
        if (stop==Overview) {
            if (t>.65f) village.drawOverviewPins(w,h);
        } else {
            // Show the merchant's route without covering him with the ledger.
            const VillagePanel collapsed;
            const auto& panel=stop==Trade ? collapsed : village.panel;
            panel.render(renderer,village.campArt,village.supplies,village.actionIcons.get(),
                         village.selected.size(),w,panelHeight,{},&village.traders);
            if (panel.menuOpen && village.storyFrame) village.drawStory(w,panelHeight);
        }
    }

    // First show the building. Then demonstrate where to buy the next level
    // using the live roster, prices and health bars. Keep the building in
    // view on short screens where the upgrade rows would be illegible.
    if ((stop==Depot || stop==Barracks) && elapsed>=duration/2) {
        using U=VillageUpgrades;
        const U::Target upgrade=stop==Depot ? U::Target{U::Village,StrategyCampaign::Depot} : U::Target{U::Squad,0};
        UpgradeMenu menu(w,h,village.upgrades.count(upgrade.tab));
        menu.s=std::min(menu.s,(ui.card.y-menu.y-10)/menu.totalHeight());
        if (menu.s>=.6f) {
            menu.draw(renderer,village.upgrades,upgrade,village.supplies.economy(),
                      village.campArt,village.friendArt,village.traders,village.mineCart);
            target.subject={};
            target.tab=menu.buy();
        }
    }

    if (stop==Depot && t==1 && target.subject.w>0) {
        const auto p=center(target.subject);
        village.pointer={p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
        village.drawBuildingHover(w,h);
    }
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    if (t>.65f && target.subject.w>0) {
        const auto& subject=target.subject;
        const SDL_FRect box{subject.x*camera.zoom+camera.offsetX,subject.y*camera.zoom+camera.offsetY,
                            subject.w*camera.zoom,subject.h*camera.zoom};
        const float gap=5+2*std::sin(static_cast<float>(elapsed)*4);
        const float thickness=static_cast<float>(std::max(2,ui.font));
        if (stop==Map) {
            const auto tile=around(center(box),PIXEL_SIZE*camera.zoom,PIXEL_SIZE*camera.zoom);
            SDL_SetRenderDrawColor(renderer,255,244,218,255);
            SDL_RenderRect(renderer,&tile);
        }
        brackets(renderer,{box.x-gap,box.y-gap,box.w+2*gap,box.h+2*gap},thickness);
        if (pointer && stop!=Depot && stop!=Hero && stop!=Squad) {
            const float scale=std::min(thickness,std::floor((box.y-gap-ui.top)/15));
            if (scale>=1)
                FigureAnimations::drawCell(renderer,pointer.get(),int(elapsed/.14)%6,6,16,16,{8,15},
                    {std::round(box.x+box.w/2),std::round(box.y-gap)},scale,SDL_FLIP_NONE);
        }
    }
    if (target.tab.w>0) {
        const auto tab=target.tab;
        brackets(renderer,{tab.x-3,tab.y-3,tab.w+6,tab.h+6},3);
    }
    drawCard(ui);
}

void Tutorial::drawCard(const Layout& ui) {
    const auto& lesson=lessons[stop];
    const auto card=ui.card;
    const float s=static_cast<float>(ui.font);
    const float x=card.x+7*s;
    fill(renderer,{card.x+3,card.y+4,card.w,card.h},{6,12,22,195});
    fill(renderer,card,ink);
    fill(renderer,{card.x,card.y,card.w,2*s},{59,77,91,255});
    const float progress=stop==Ready ? 1.f : static_cast<float>((int(stop)+elapsed/duration)/std::size(lessons));
    fill(renderer,{card.x,card.y,card.w*progress,2*s},mint);

    Text text(ui.font,gold,1,renderer);
    const auto label=[&](SDL_FRect box,const std::string& value,SDL_Color color,int size) {
        text.setScale(size);
        while (size>1 && text.measureTextWidth(value)>box.w-6) text.setScale(--size);
        text.setColor(color);
        const auto p=center(box);
        text.drawText(std::round(p.x-text.measureTextWidth(value)/2.f),
                      std::round(p.y-text.lineHeight()/2.f),value,false);
    };
    const auto number=std::to_string(stop+1)+"/"+std::to_string(std::size(lessons));
    text.setColor(mint);
    text.drawText(x,card.y+9*s,number,false);
    const auto titleX=x+text.measureTextWidth(number)+7*s;
    const std::string title=stop==Wood && village.noticeTime>0 ? village.repairNotice : lesson.title;
    text.setScale(ui.font+1);
    for (int size=ui.font+1;size>1 && titleX+text.measureTextWidth(title)>=ui.buttons[Close].x-6;--size)
        text.setScale(size-1);
    text.setColor(gold);
    text.drawText(titleX,card.y+11.5f*s-text.lineHeight()/2.f,title,false);
    fill(renderer,ui.buttons[Close],pressed==Close ? mint : SDL_Color{45,60,82,255});
    label(ui.buttons[Close],"X",pressed==Close ? ink : paper,ui.font+1);

    float y=card.y+21*s;
    text.setColor(paper);
    text.setScale(ui.font);
    for (const auto& line : ui.lines) {
        text.drawText(x,y,line,false);
        y+=9*s;
    }
    const char* labels[]{i18n::tr("ZURUECK"),stop==Ready ? i18n::tr("VON VORN") : paused ? i18n::tr("AUTO") : i18n::tr("PAUSE"),
                         stop==Ready ? i18n::tr("FERTIG") : stop==Map ? i18n::tr("ZUM GEBIET") : i18n::tr("WEITER")};
    for (const auto action : {Back,Play,Next}) {
        const auto rect=ui.buttons[action];
        const bool disabled=stop==Map && action==Back;
        const auto bg=pressed==action ? mint : action==Next ? gold : SDL_Color{45,60,82,255};
        fill(renderer,rect,bg);
        const auto color=disabled ? SDL_Color{112,131,153,255} : action==Next || pressed==action ? ink : paper;
        label(rect,labels[action],color,ui.font);
    }
}
