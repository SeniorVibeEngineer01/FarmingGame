#include "start_menu.h"
#include "game/i18n/language.h"

void StartMenu::openWorld(const SoloWorld& world) {
    change(Worlds);
    start(world.folder(),world.seed,SceneManager::Hidden,SoloWorld::display(world.name));
}

void StartMenu::selectInput(int index) {
    focus=index;
    replaceInput=true;
    if (auto* window=SDL_GetRenderWindow(renderer)) {
        if (index==0 || (index==1 && editing<0)) {
            const auto box=items()[index].bounds;
            SDL_Rect area{int(box.x),int(box.y),int(box.w),int(box.h)};
            SDL_SetTextInputArea(window,&area,0);
            SDL_StartTextInput(window);
        } else SDL_StopTextInput(window);
    }
}

void StartMenu::copySeed(const std::string& value) {
    if (!SoloWorld::parseSeed(value)) status=i18n::tr("SEED VON 0 BIS 4294967295 EINGEBEN");
    else status=SDL_SetClipboardText(value.c_str()) ? i18n::tr("SEED KOPIERT") : i18n::tr("KOPIEREN FEHLGESCHLAGEN");
}

void StartMenu::pasteSeed() {
    selectInput(1);
    char* value=SDL_GetClipboardText();
    if (value && *value) input(value);
    else status=i18n::tr("ZWISCHENABLAGE IST LEER");
    SDL_free(value);
}

void StartMenu::input(const char* text) {
    if (!text || !*text) return;
    auto& field=focus ? seedText : name;
    std::string value=replaceInput ? "" : field;
    value+=text;
    if (focus) {
        const auto first=value.find_first_not_of(" \t\r\n");
        if (first!=value.npos) value=value.substr(first,value.find_last_not_of(" \t\r\n")-first+1);
        if (!SoloWorld::parseSeed(value) || value.size()>10) {
            // An invalid paste must never silently start a world with the old random seed.
            seedText.clear();
            status=i18n::tr("SEED VON 0 BIS 4294967295 EINGEBEN");
            return;
        }
    } else {
        const auto shown=SoloWorld::display(value);
        if (shown.empty() || shown.size()>SoloWorld::maxName) {
            status=i18n::tr("NAME MIT BIS ZU 20 ZEICHEN");
            return;
        }
    }
    field=std::move(value);
    replaceInput=false;
    status.clear();
}

void StartMenu::worldAction(Action action) {
    const auto& root=owner.villageDirectory;
    switch (action) {
    case Solo:
        worlds=SoloWorld::list(root);
        firstWorld=0;
        return change(Worlds);
    case OpenWorld: return openWorld(worlds[items()[focus].world]);
    case CopySeed: return copySeed(std::to_string(worlds[items()[focus].world].seed));
    case Previous: case Next:
        firstWorld+=action==Next ? pageSize : -pageSize;
        focus=0;
        return;
    case NewWorld:
        editing=-1;
        name=i18n::format("WELT {0}",{std::to_string(worlds.size()+1)});
        seedText=std::to_string(SDL_rand_bits());
        return change(WorldForm);
    case EditWorld:
        editing=items()[focus].world;
        name=worlds[editing].name;
        seedText=std::to_string(worlds[editing].seed);
        return change(WorldForm);
    case WorldName: return selectInput(0);
    case Seed: return selectInput(1);
    case Roll:
        seedText=std::to_string(SDL_rand_bits());
        return selectInput(1);
    case Paste: return pasteSeed();
    case Confirm:
        if (name.find_first_not_of(' ')==name.npos) {
            status=i18n::tr("BITTE EINEN NAMEN EINGEBEN");
            return selectInput(0);
        }
        if (editing>=0) {
            if (worlds[editing].rename(root,name)) return change(Worlds);
        } else {
            const auto seed=SoloWorld::parseSeed(seedText);
            if (!seed) {
                status=i18n::tr("SEED VON 0 BIS 4294967295 EINGEBEN");
                return selectInput(1);
            }
            if (auto created=SoloWorld::create(root,name,*seed)) return openWorld(*created);
        }
        status=i18n::tr("SPEICHERORT NICHT VERFUEGBAR");
        return;
    default: break;
    }
}
