#include "start_menu.h"
#include "game/i18n/language.h"
#include "scene_factory.h"
#include "engine/ui/text.h"
#include "engine/view/figure_animations.h"

namespace {
constexpr SDL_Color ivory{255,248,213,255},gold{255,206,100,255},ink{12,23,39,255};
struct Layout {
    float x,y,scale;
    Layout(int w,int h) : x(w*.5f),y(h*.5f),scale(std::max(.1f,std::min(w/330.f,h/270.f))) {}
    SDL_FRect box(float cx,float cy,float width,float height) const {
        // Keep the nine-slice button edges together at fractional display scales.
        return {std::round(x+(cx-width/2)*scale),std::round(y+(cy-135-height/2)*scale),
                std::round(width*scale),std::round(height*scale)};
    }
};
// Six pixels of travel margin leave room for the grip at both ends.
SDL_FRect sliderTrack(SDL_FRect bounds) {
    const float scale=bounds.w/80;
    const float inset=std::round(6*scale),height=std::round(7*scale);
    return {bounds.x+inset,std::round(bounds.y+(bounds.h-height)/2),bounds.w-2*inset,height};
}

constexpr const char* qualityNames[]={"SPARSAM","BALANCIERT","HOCH"};
constexpr const char* direction[]={"OBEN","LINKS","UNTEN","RECHTS"};
constexpr const char* commands[]={"BAUEN","KASERNE","DORF","HANDEL","KARTE"};
static_assert(std::size(commands)==GameSettings::ShortcutCount);
}

StartMenu::StartMenu(SDL_Renderer* r,SceneManager& sm)
    : renderer(r),owner(sm),art(FigureAnimations::load(r,"assets/menu.png"),SDL_DestroyTexture),
      logo(FigureAnimations::load(r,"assets/morgenhain.png"),SDL_DestroyTexture),
      crest(FigureAnimations::load(r,"assets/morgenhain_crest.png"),SDL_DestroyTexture),
      worldArt(FigureAnimations::load(r,"assets/world_icons.png"),SDL_DestroyTexture),landscape(r) {
    i18n::select(owner.settings.language);
}

StartMenu::~StartMenu() {
    if (page==Direct || page==WorldForm) {
        if (auto* window=SDL_GetRenderWindow(renderer)) SDL_StopTextInput(window);
    }
}

bool StartMenu::handlesEscape() const { return page!=Home || game!=nullptr; }

void StartMenu::change(Page next) {
    if (auto* window=SDL_GetRenderWindow(renderer)) {
        if (next==Direct) SDL_StartTextInput(window);
        else if (page==Direct || page==WorldForm) SDL_StopTextInput(window);
    }
    page=next;
    slider.reset();
    status.clear();
    binding=-1;
    focus=0;
    if (page==WorldForm) selectInput(0);
}

void StartMenu::leave() {
    const bool online=bool(lan);
    game.reset();
    lan.reset();
    if (online) return change(Multiplayer);
    if (page==WorldForm) return change(Worlds);
    if (page==Settings && !owner.villageDirectory.empty() && !owner.settings.save(owner.villageDirectory)) {
        change(Home);
        status=i18n::tr("EINSTELLUNGEN KONNTEN NICHT GESPEICHERT WERDEN");
        return;
    }
    change(page==Direct ? Multiplayer : Home);
}

void StartMenu::start(const std::filesystem::path& profile,unsigned seed,
                      SceneManager::Chronicle mode,std::string title) {
    auto session=std::make_unique<SceneManager>();
    session->worldSeed=seed;
    session->menuEnabled=true;
    session->settings=owner.settings;
    session->villageDirectory=owner.villageDirectory;
    if (!profile.empty() && !session->villageDirectory.empty()) {
        session->villageDirectory/=profile;
        std::error_code error;
        std::filesystem::create_directories(session->villageDirectory,error);
        if (error) {
            leave();
            status=i18n::tr("SPEICHERORT NICHT VERFUEGBAR");
            return;
        }
    }
    session->chronicle=mode;
    session->worldName=std::move(title);
    session->setScene(makeWorldScene(renderer,*session));
    game=std::move(session);
}

std::vector<StartMenu::Item> StartMenu::items() const {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    Layout layout(w,h);
    std::vector<Item> entries;
    const auto add=[&](Action action,float y,const std::string& value,float x=0,float width=160,float height=22) {
        entries.push_back({action,layout.box(x,y,width,height),value});
    };
    if (page==Home) {
        add(Solo,115,i18n::tr("EINZELSPIELER"),0,160,24);
        add(Multi,144,i18n::tr("MEHRSPIELER"),0,160,24);
        add(Story,173,i18n::tr("STORYMODUS"),0,160,24);
        add(Options,209,i18n::tr("EINSTELLUNGEN"),0,160,24);
    } else if (page==Worlds) {
        for (int i=firstWorld;i<std::min(int(worlds.size()),firstWorld+pageSize);++i) {
            const float y=61+32.f*(i-firstWorld);
            add(OpenWorld,y,worlds[i].name,-57,144,28);
            entries.back().world=i;
            add(CopySeed,y,std::to_string(worlds[i].seed),57,80,28);
            entries.back().world=i;
            if (worlds[i].id) {
                add(EditWorld,y,"",115,28,28);
                entries.back().world=i;
            }
        }
        if (firstWorld) add(Previous,188,"<",-69,46,19);
        if (firstWorld+pageSize<int(worlds.size())) add(Next,188,">",69,46,19);
        add(NewWorld,233,i18n::tr("NEUE WELT"),-54,146,25);
        add(Back,233,i18n::tr("ZURUECK"),77,100,25);
    } else if (page==WorldForm) {
        add(WorldName,73,SoloWorld::display(name),0,234,26);
        if (editing<0) {
            add(Seed,124,seedText,-54,126,26);
            add(Roll,124,"",29,32,26);
            add(Paste,124,i18n::tr("EINFUEGEN"),83,68,26);
        }
        add(Confirm,191,editing<0?i18n::tr("ERSTELLEN UND SPIELEN"):i18n::tr("SPEICHERN"),0,234,26);
        add(Back,230,i18n::tr("ABBRECHEN"),0,116);
    } else if (page==Multiplayer) {
        add(Demo1,68,i18n::tr("MIRAS BLUETENTAL"),0,196);
        add(Demo2,92,i18n::tr("FINNS FELSENHAIN"),0,196);
        add(Demo3,116,i18n::tr("NOAS FLUSSAUE"),0,196);
        add(Host,162,i18n::tr("WELT OEFFNEN"),0,196);
        add(Join,186,i18n::tr("DIREKT BEITRETEN"),0,196);
        add(Back,231,i18n::tr("ZURUECK"),0,116);
    } else if (page==Direct) {
        add(Address,109,address.empty()?"IP:PORT":address,0,208,26);
        add(Connect,148,i18n::tr("BEITRETEN"));
        add(Back,219,i18n::tr("ZURUECK"),0,116);
    } else if (page==Lobby) {
        if (lan->state()==LanSession::Request) add(Accept,158,i18n::tr("GAST ZULASSEN"));
        add(Back,218,i18n::tr("ABBRECHEN"),0,116);
    } else {
        const auto& s=owner.settings;
        add(Graphics,56,i18n::tr(qualityNames[s.quality]),-84,78);
        add(Language,56,i18n::nativeName(s.language),0,78);
        add(Rate,56,s.fps?std::to_string(s.fps)+" FPS":i18n::tr("OFFEN"),84,78);
        for (int i=0;i<3;++i)
            add(Action(Master+i),103,std::to_string(s.volume[i])+" %",(i-1)*84.f,80,26);
        const auto keyLabel=[&](int i, SDL_Scancode key) {
            return binding==i ? "..." : GameSettings::keyName(key);
        };
        for (int i=0;i<4;++i)
            add(Action(Up+i),151,keyLabel(i,s.camera[i]),(i-1.5f)*63,58,20);
        for (int i=0;i<GameSettings::ShortcutCount;++i)
            add(Action(Build+i),190,keyLabel(4+i,s.shortcuts[i]),(i-2.f)*50,46,20);
        add(Reset,233,i18n::tr("STANDARD"),-64,118);
        add(Back,233,i18n::tr("FERTIG"),64,118);
    }
    return entries;
}

void StartMenu::activate(Action action,int step) {
    auto& settings=owner.settings;
    status.clear();
    switch (action) {
    case Solo: case OpenWorld: case NewWorld: case EditWorld: case CopySeed:
    case Next: case Previous: case WorldName: case Seed: case Roll: case Paste: case Confirm:
        return worldAction(action);
    case Story: start("",storySeed,SceneManager::Following); break;
    case Demo1: start("demo-mira",86231); break;
    case Demo2: start("demo-finn",45325); break;
    case Demo3: start("demo-noa",91912); break;
    case Multi: change(Multiplayer); break;
    case Options: change(Settings); break;
    case Reset: settings={}; i18n::select(settings.language); binding=-1; break;
    case Language:
        settings.language=i18n::cycle(settings.language,step);
        i18n::select(settings.language);
        break;
    case Back: leave(); break;
    case Join: change(Direct); break;
    case Address:
        if (auto* window=SDL_GetRenderWindow(renderer)) SDL_StartTextInput(window);
        break;
    case Host: case Connect:
        lan=std::make_unique<LanSession>();
        if (action==Host ? lan->host() : lan->join(address)) change(Lobby);
        else {
            lan.reset();
            status=action==Host?i18n::tr("PORT 37241 BELEGT"):i18n::tr("LAN ADRESSE PRUEFEN");
        }
        break;
    case Accept:
        lan->approve();
        start("coop",owner.worldSeed);
        break;
    case Graphics: settings.quality=GameSettings::Quality((settings.quality+3+step)%3); break;
    case Rate: {
        constexpr std::array rates{30,60,120,0};
        const auto i=std::find(rates.begin(),rates.end(),settings.fps)-rates.begin();
        settings.fps=rates[(i+4+step)%4];
        break;
    }
    case Master: case Music: case Effects: {
        int& level=settings.volume[action-Master];
        level=std::clamp(level+step,0,100);
        break;
    }
    default: binding=action-Up; break;
    }
}

void StartMenu::handleEvent(SDL_Event& event) {
    const bool key=event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat;
    const auto code=key ? event.key.scancode : SDL_SCANCODE_UNKNOWN;
    const bool escape=code==SDL_SCANCODE_ESCAPE;
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (game) {
        if (escape && !game->handlesEscape()) {
            if (!game->returnToPreviousAfterEvent()) return leave();
            SDL_Event back{};
            game->handleEvent(back);
        } else game->handleEvent(event);
        if (game->menuRequested) leave();
        return;
    }
    if (escape) {
        if (binding!=-1) { binding=-1; status.clear(); return; }
        return leave();
    }
    if (lan && lan->state()==LanSession::Playing) return lan->control(event,w,h,owner.settings);
    if (binding!=-1 && key) {
        if (owner.settings.bind(binding,code)) { status.clear(); binding=-1; }
        else status=i18n::tr("NUR A BIS Z ODER 0 BIS 9   ESC BRICHT AB");
        return;
    }
    if (page==Worlds && event.type==SDL_EVENT_MOUSE_WHEEL) {
        if (event.wheel.y>0 && firstWorld) activate(Previous);
        if (event.wheel.y<0 && firstWorld+pageSize<int(worlds.size())) activate(Next);
        return;
    }
    if (page==WorldForm && (focus==0 || (focus==1 && editing<0))) {
        if (event.type==SDL_EVENT_TEXT_INPUT) return input(event.text.text);
        if (event.type==SDL_EVENT_KEY_DOWN) {
            const bool ctrl=(event.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI))!=0;
            auto& field=focus ? seedText : name;
            if (ctrl && code==SDL_SCANCODE_A) { replaceInput=true; return; }
            if (ctrl && code==SDL_SCANCODE_C && focus) return copySeed(seedText);
            if (ctrl && code==SDL_SCANCODE_V) {
                if (focus) return pasteSeed();
                char* paste=SDL_GetClipboardText();
                input(paste);
                SDL_free(paste);
                return;
            }
            if (event.key.scancode==SDL_SCANCODE_BACKSPACE || event.key.scancode==SDL_SCANCODE_DELETE) {
                if (replaceInput) field.clear();
                else if (!field.empty()) {
                    if (static_cast<unsigned char>(field.back())>=128) field.pop_back();
                    field.pop_back();
                }
                replaceInput=false;
                status.clear();
                return;
            }
            if (code==SDL_SCANCODE_SPACE) return;
            if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER) {
                if (!focus && editing<0) return selectInput(1);
                return activate(Confirm);
            }
        }
    }
    if (page==Direct) {
        auto insert=[&](const char* s) {
            if (!s) return;
            for (;*s && address.size()<21;++s)
                if ((*s>='0' && *s<='9') || *s=='.' || *s==':') address+=*s;
            status.clear();
        };
        if (event.type==SDL_EVENT_TEXT_INPUT) return insert(event.text.text);
        if (code==SDL_SCANCODE_V && (event.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI))) {
            char* paste=SDL_GetClipboardText();
            insert(paste);
            SDL_free(paste);
            return;
        }
        if (event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_BACKSPACE && !address.empty())
            address.pop_back();
    }
    const auto entries=items();
    const int count=static_cast<int>(entries.size());
    if (slider) {
        if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST ||
            (event.type==SDL_EVENT_FINGER_CANCELED && slider->touch && event.tfinger.fingerID==slider->finger))
            slider.reset();
        if (event.type==SDL_EVENT_KEY_DOWN) return;
    }
    if (event.type==SDL_EVENT_KEY_DOWN && entries[focus].isSlider()) {
        const auto focused=entries[focus].action;
        switch (event.key.scancode) {
        case SDL_SCANCODE_LEFT: return activate(focused,-1);
        case SDL_SCANCODE_RIGHT: return activate(focused,1);
        case SDL_SCANCODE_HOME: return activate(focused,-100);
        case SDL_SCANCODE_END: return activate(focused,100);
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: return;
        default: break;
        }
    }
    if (key) {
        if (page==WorldForm && (code==SDL_SCANCODE_DOWN || code==SDL_SCANCODE_TAB ||
            code==SDL_SCANCODE_UP || code==SDL_SCANCODE_LEFT || code==SDL_SCANCODE_RIGHT)) {
            const bool back=code==SDL_SCANCODE_UP || code==SDL_SCANCODE_LEFT ||
                            (code==SDL_SCANCODE_TAB && (event.key.mod&SDL_KMOD_SHIFT));
            return selectInput((focus+(back?-1:1)+count)%count);
        }
        if (code==SDL_SCANCODE_DOWN || code==SDL_SCANCODE_TAB) focus=(focus+1)%count;
        if (code==SDL_SCANCODE_UP) focus=(focus+count-1)%count;
        const auto action=entries[focus].action;
        if (code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER || code==SDL_SCANCODE_SPACE)
            activate(action==Address ? Connect : action);
        if (code==SDL_SCANCODE_RIGHT || code==SDL_SCANCODE_LEFT) {
            const int step=code==SDL_SCANCODE_LEFT?-1:1;
            if (action==Graphics || action==Language || action==Rate) activate(action,step);
            else focus=(focus+step+count)%count;
        }
        return;
    }
    const bool touch=event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_MOTION ||
                     event.type==SDL_EVENT_FINGER_UP;
    const bool down=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_FINGER_DOWN;
    const bool up=event.type==SDL_EVENT_MOUSE_BUTTON_UP || event.type==SDL_EVENT_FINGER_UP;
    SDL_FPoint point;
    if (touch) point={event.tfinger.x*w,event.tfinger.y*h};
    else if (event.type==SDL_EVENT_MOUSE_MOTION && event.motion.which!=SDL_TOUCH_MOUSEID)
        point={event.motion.x,event.motion.y};
    else if ((up || down) && event.button.which!=SDL_TOUCH_MOUSEID &&
             (event.button.button==SDL_BUTTON_LEFT || event.button.button==SDL_BUTTON_RIGHT))
        point={event.button.x,event.button.y};
    else return;

    // Keep the initiating pointer on its channel, even outside the track.
    // Releasing over another control must not activate it.
    const auto adjust=[&](const Item& item) {
        const auto track=sliderTrack(item.bounds);
        const float fraction=std::clamp((point.x-track.x)/track.w,0.f,1.f);
        owner.settings.volume[item.action-Master]=int(std::round(100*fraction));
    };
    if (slider) {
        if (touch!=slider->touch || (touch && event.tfinger.fingerID!=slider->finger) ||
            (!touch && (down || up) && event.button.button!=SDL_BUTTON_LEFT)) return;
        adjust(entries[slider->index]);
        if (up) slider.reset();
        return;
    }
    if ((touch || page==WorldForm) && !down && !up) return;
    for (int i=0;i<count;++i) {
        const auto& item=entries[i];
        if (!SDL_PointInRectFloat(&point,&item.bounds)) continue;
        if (down) {
            if (!item.isSlider() || (!touch && event.button.button!=SDL_BUTTON_LEFT)) return;
            slider=Drag{i,touch,touch ? event.tfinger.fingerID : 0};
            focus=i;
            binding=-1;
            status.clear();
            return adjust(item);
        }
        focus=i;
        if (up && !item.isSlider()) {
            binding=-1;
            const auto action=item.action;
            if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.button==SDL_BUTTON_RIGHT) {
                if (action==Graphics || action==Language || action==Rate) activate(action,-1);
            } else activate(action);
        }
        return;
    }
}

void StartMenu::update(double dt) {
    if (!game) clock+=dt;
    if (lan) {
        int w,h;
        SDL_GetRenderOutputSize(renderer,&w,&h);
        const auto before=lan->state();
        lan->poll(game.get(),w,h);
        if (lan->state()==LanSession::Failed) {
            leave();
            status=before==LanSession::Playing?i18n::tr("VERBINDUNG BEENDET"):i18n::tr("VERBINDUNG FEHLGESCHLAGEN");
        } else if (lan->state()!=before) focus=0;
    }
    if (game) {
        if (game->menuRequested) return leave();
        game->update(dt);
    }
}

void StartMenu::backdrop(int w,int h) {
    SDL_SetRenderDrawColor(renderer,12,23,39,255);
    SDL_RenderClear(renderer);
    landscape.render(renderer,w,h,clock,owner.settings.quality);
    if (page==Home) return;
    const SDL_FRect shade{34,74,2,2};
    SDL_SetTextureAlphaMod(art.get(),161);
    SDL_RenderTexture(renderer,art.get(),&shade,nullptr);
    SDL_SetTextureAlphaMod(art.get(),255);
}

void StartMenu::render(double fps) {
    if (game) {
        game->render(fps);
        if (lan) lan->publish(renderer,game->combatMusic());
        return;
    }
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (lan && lan->state()==LanSession::Playing) return lan->display(renderer,w,h);
    backdrop(w,h);
    Layout layout(w,h);
    auto label=[&](const std::string& value,float x,float y,float size,SDL_Color color,float width=300) {
        const auto center=layout.box(x,y,0,0);
        int px=std::max(1,int(std::round(size*layout.scale)));
        Text font(px,ink,1,renderer);
        font.fitLabel(value,width*layout.scale,8*size*layout.scale,px);
        px=font.getScale();
        const auto left=std::round(center.x-font.measureTextWidth(value)/2.f);
        const auto top=std::round(center.y-font.labelHeight(value)/2.f);
        const float depth=std::max(1.f,std::round(px*.55f));
        font.drawText(left,top+depth,value,false);
        if (px>=4) {
            font.drawText(left-depth,top,value,false);
            font.drawText(left+depth,top,value,false);
            font.drawText(left,top-depth,value,false);
        }
        font.setColor(color);
        font.drawText(left,top,value,false);
    };
    auto paint=[&](SDL_FRect source,SDL_FRect destination) {
        SDL_RenderTexture(renderer,art.get(),&source,&destination);
    };
    const auto icon=[&](int index,float x,float y,float side) {
        const SDL_FRect src{16.f*index,0,16,16},dst=layout.box(x,y,side,side);
        SDL_RenderTexture(renderer,worldArt.get(),&src,&dst);
    };
    const auto entries=items();
    if (page==Home) {
        const auto emblem=layout.box(0,32,120,48);
        SDL_RenderTexture(renderer,crest.get(),nullptr,&emblem);
        const auto title=layout.box(0,77,220,36);
        SDL_RenderTexture(renderer,logo.get(),nullptr,&title);
        if (focus==Story) label(i18n::tr("DEIN DORF   MIT GESCHICHTE"),0,243,1,ivory);
    } else {
        const SDL_FRect source{0,73,32,32},panel=layout.box(0,134,288,260);
        SDL_RenderTexture9Grid(renderer,art.get(),&source,4,4,4,5,layout.scale,&panel);
        if (page==Worlds) {
            label(i18n::tr("MEINE WELTEN"),0,24,2,gold);
            if (worlds.empty()) {
                icon(0,0,91,48);
                label(i18n::tr("NOCH KEINE WELTEN"),0,134,1.5f,ivory);
                label(i18n::tr("LEGE DEINE ERSTE WELT AN"),0,151,1,gold);
            } else {
                label(i18n::tr("SPIELEN"),-57,40,1,ivory);
                label(i18n::tr("SEED KOPIEREN"),57,40,1,ivory);
                if (int(worlds.size())>pageSize)
                    label(std::to_string(firstWorld/pageSize+1)+" / "+
                          std::to_string((worlds.size()+pageSize-1)/pageSize),0,188,1,ivory);
                if (status.empty()) {
                    if (const auto& entry=entries[focus]; entry.action==EditWorld)
                        label(i18n::tr("UMBENENNEN"),0,208,1,gold);
                    else if (entry.world>=0 && !worlds[entry.world].id)
                        label(i18n::tr("URSPRUENGLICHE WELT MIT STORY"),0,208,1,gold);
                }
            }
        } else if (page==WorldForm) {
            label(editing<0 ? i18n::tr("NEUE WELT") : i18n::tr("UMBENENNEN"),0,25,2,gold);
            label(i18n::tr("NAME DER WELT"),0,51,1,ivory);
            if (editing<0) {
                label("SEED",-54,102,1,ivory);
                label(i18n::tr("ZUFALL"),29,102,1,ivory);
                if (status.empty()) label(i18n::tr("GLEICHER SEED   GLEICHE KARTE"),0,155,1,gold);
            } else label("SEED   "+seedText,0,120,1,ivory);
        } else if (page==Settings) {
            label(i18n::tr("EINSTELLUNGEN"),0,23,2,gold);
            label(i18n::tr("GRAFIK"),-84,38,1,ivory);
            label(i18n::tr("SPRACHE"),0,38,1,ivory);
            label(i18n::tr("BILDRATE"),84,38,1,ivory);
            label(i18n::tr("GESAMT"),-84,87,1,ivory);
            label(i18n::tr("MUSIK"),0,87,1,ivory);
            label(i18n::tr("EFFEKTE"),84,87,1,ivory);
            for (int i=0;i<4;++i) label(i18n::tr(direction[i]),(i-1.5f)*63,134,1,ivory);
            for (int i=0;i<GameSettings::ShortcutCount;++i)
                label(i18n::tr(commands[i]),(i-2.f)*50,173,1,ivory,48);
            if (status.empty() && binding==-1) {
                if (focus==0) label(i18n::tr("SPARSAM   RUHIGES WASSER UND WENIGER DETAILS"),0,211,1,gold,248);
                if (focus==2) label(i18n::tr("PFEILTASTEN WECHSELN DIE BILDRATE"),0,211,1,gold,248);
            }
        } else if (page==Multiplayer) {
            label(i18n::tr("MEHRSPIELER"),0,24,2,gold);
            label(i18n::tr("TESTWELTEN   LOKAL"),0,48,1,ivory);
            label(i18n::tr("LAN   GETEILTES DORF"),0,143,1,ivory);
        } else {
            label(page==Direct?i18n::tr("DIREKT BEITRETEN"):i18n::tr("LAN SPIEL"),0,35,2,gold,245);
            label(i18n::tr("GEMEINSAME KAMERA UND TRUPPEN"),0,56,1,ivory);
            if (page==Direct) {
                label(i18n::tr("IP DES GASTGEBERS"),0,83,1,ivory);
                label(i18n::tr("STANDARDPORT 37241"),0,126,1,gold);
            } else {
                const auto state=lan->state();
                label(state==LanSession::Request?i18n::tr("ANFRAGE VON"):state==LanSession::Listening?i18n::tr("DEINE LAN ADRESSE"):i18n::tr("VERBINDE MIT"),0,85,1,ivory);
                label(lan->address(),0,108,2,gold,240);
                label(state==LanSession::Request?i18n::tr("NUR VERTRAUTE SPIELER ZULASSEN"):i18n::tr("WARTE AUF MITSPIELER"),0,134,1,ivory);
                label(i18n::tr("DER GASTGEBER SPEICHERT"),0,187,1,ivory);
            }
        }
    }
    for (int i=0;i<static_cast<int>(entries.size());++i) {
        const auto& item=entries[i];
        const bool main=page==Home;
        const float x=(item.bounds.x+item.bounds.w*.5f-layout.x)/layout.scale;
        const float y=(item.bounds.y+item.bounds.h*.5f-layout.y)/layout.scale+134;
        if (item.isSlider()) {
            auto track=sliderTrack(item.bounds);
            paint({65,108,68,7},track);
            const float fill=std::round(track.w*owner.settings.volume[item.action-Master]/100.f);
            track.w=fill;
            if (fill>0) paint({65,116,68,7},track);
            auto grip=layout.box(x,103,11,15);
            grip.x=std::round(track.x+fill-grip.w*.5f);
            paint({focus==i ? 148.f : 135.f,108,11,15},grip);
            label(item.label,x,118,1,focus==i ? gold : ivory,78);
            continue;
        }
        const int row=focus==i?1:(item.action==Back || item.action==Options || item.action==Reset ? 2 : 0);
        const SDL_FRect button{0,float(row*24),160,24};
        const float edge=(item.action==EditWorld || item.action==Roll) ? 5.f : 12.f;
        SDL_RenderTexture9Grid(renderer,art.get(),&button,edge,edge,6,6,layout.scale,&item.bounds);
        if (item.action==OpenWorld || item.action==CopySeed) {
            const bool copy=item.action==CopySeed;
            icon(copy?1:0,x-(copy?23:51),y,14);
            label(copy ? item.label : SoloWorld::display(item.label),x+8,y,copy?1.f:1.25f,
                  focus==i?gold:ivory,copy?42.f:100.f);
            continue;
        }
        if (item.action==Roll || item.action==EditWorld) {
            icon(item.action==Roll?3:2,x,y,16);
            continue;
        }
        if (item.action==Seed || item.action==WorldName) {
            const bool cursor=focus==i && !replaceInput && std::fmod(clock,1.)<.6;
            label(item.label+(cursor?"|":""),x,y,1.5f,focus==i?gold:ivory,item.bounds.w/layout.scale-20);
            continue;
        }
        if (main) paint({float(i*16),107,16,16},layout.box(-58,y,16,16));
        label(item.label,x+(main?7:0),y,main?1.5f:1.25f,focus==i?gold:ivory,item.bounds.w/layout.scale-(main?47:23));
    }
    if (!status.empty()) {
        const float y=page==Home?248.f:page==Settings?211.f:page==Worlds?208.f:
                      page==WorldForm?155.f:page==Multiplayer?206.f:183.f;
        label(status,0,y,1,gold,245);
    }
}
