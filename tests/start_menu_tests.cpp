#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include "game/core/consts.h"
#include "game/controller/start_menu.h"
#include "game/i18n/language.h"
#include "game/controller/tile_scene.h"
#include "game/model/fourth_beat.h"
#include "game/model/world_model.h"
#include <sstream>
#include "engine/input/camera_pan.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <utility>

uint32_t g_tilesRendered=0, g_glyphRectsDrawn=0;

namespace {
void require(bool ok,const char* why) {
    if (!ok) {
        std::fprintf(stderr,"%s (%s)\n",why,SDL_GetError());
        std::exit(1);
    }
}

struct Screen {
    SDL_Surface* image;
    SDL_Renderer* renderer;
    Screen(int width,int height) : image(SDL_CreateSurface(width,height,SDL_PIXELFORMAT_RGBA32)),
        renderer(SDL_CreateSoftwareRenderer(image)) { require(renderer,"Create a software renderer"); }
    ~Screen() { SDL_DestroyRenderer(renderer); SDL_DestroySurface(image); }
    unsigned sample() {
        SDL_RenderPresent(renderer);
        unsigned value=0;
        for (int y=0;y<image->h;y+=5) {
            const auto* row=reinterpret_cast<const Uint8*>(image->pixels)+image->pitch*y;
            for (int x=0;x<image->w;x+=5)
                for (int c=0;c<3;++c) value=value*31+row[4*x+c];
        }
        return value;
    }
};

void key(Scene& menu,SDL_Scancode code) {
    SDL_Event e{};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=code;
    menu.handleEvent(e);
}

void typeText(Scene& menu,const char* text) {
    SDL_Event e{};
    e.type=SDL_EVENT_TEXT_INPUT;
    e.text.text=text;
    menu.handleEvent(e);
}

void click(Scene& menu,float x,float y,bool touch=false) {
    SDL_Event e{};
    if (touch) {
        e.type=SDL_EVENT_FINGER_DOWN;
        e.tfinger.x=x/960; e.tfinger.y=y/540;
    } else {
        e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button=SDL_BUTTON_LEFT;
        e.button.down=true;
        e.button.x=x; e.button.y=y;
    }
    menu.handleEvent(e);
    e.type=touch?SDL_EVENT_FINGER_UP:SDL_EVENT_MOUSE_BUTTON_UP;
    if (!touch) e.button.down=false;
    menu.handleEvent(e);
}

void checkSliders(StartMenu& menu,GameSettings& settings) {
    auto mouse=[&](Uint32 type,float x,float y) {
        SDL_Event e{};
        e.type=type;
        if (type==SDL_EVENT_MOUSE_MOTION) {
            e.motion.x=x;
            e.motion.y=y;
            e.motion.state=SDL_BUTTON_LMASK;
        } else {
            e.button.x=x;
            e.button.y=y;
            e.button.button=SDL_BUTTON_LEFT;
        }
        menu.handleEvent(e);
    };
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,278,206);
    require(settings.volume[0]==25,"Pressing the master track sets its absolute value");
    mouse(SDL_EVENT_MOUSE_MOTION,312,206);
    require(settings.volume[0]==50,"Dragging updates the mix before release");
    mouse(SDL_EVENT_MOUSE_MOTION,5,205);
    require(settings.volume[0]==0,"Dragging below the range mutes the master");
    mouse(SDL_EVENT_MOUSE_BUTTON_UP,608,466);
    require(menu.handlesEscape() && settings.volume==std::array{100,60,80},
            "Dragging across another channel to Done only changes the original slider");
    key(menu,SDL_SCANCODE_RIGHT);
    require(settings.volume[0]==100,"Increasing full volume does not wrap to mute");
    key(menu,SDL_SCANCODE_HOME);
    key(menu,SDL_SCANCODE_LEFT);
    require(settings.volume[0]==0,"Keyboard adjustments stop at mute");
    key(menu,SDL_SCANCODE_END);
    key(menu,SDL_SCANCODE_LEFT);
    require(settings.volume[0]==99,"Keyboard adjusts by one percent");

    auto touch=[&](Uint32 type,SDL_FingerID finger,float x) {
        SDL_Event e{};
        e.type=type;
        e.tfinger.fingerID=finger;
        e.tfinger.x=x/960;
        e.tfinger.y=206.f/540;
        menu.handleEvent(e);
    };
    touch(SDL_EVENT_FINGER_DOWN,1,480);
    touch(SDL_EVENT_FINGER_MOTION,1,514);
    touch(SDL_EVENT_FINGER_UP,2,648);
    require(settings.volume==std::array{99,75,80},"Only the initiating finger controls music");
    touch(SDL_EVENT_FINGER_CANCELED,1,0);
    touch(SDL_EVENT_FINGER_MOTION,1,412);
    require(settings.volume[1]==75,"Cancelling a touch releases its grip");
    click(menu,352,466);
    require(settings.volume==GameSettings{}.volume,"Reset restores the three volume sliders");
}

void checkMenuVisitors() {
    Screen screen(960,540);
    Sunrise landscape(screen.renderer,123);
    const auto render=[&](double seconds) {
        // With camera drift and water turned off, only the actors and wind move.
        landscape.render(screen.renderer,960,540,seconds,GameSettings::Economy);
        return screen.sample();
    };
    const auto region=[&](int left,int top,int w,int h) {
        unsigned hash=0;
        for (int y=top;y<top+h;++y) {
            const auto* row=static_cast<const Uint8*>(screen.image->pixels)+screen.image->pitch*y;
            for (int x=4*left;x<4*(left+w);++x) hash=hash*31+row[x];
        }
        return hash;
    };
    const auto flags=[&] { return region(730,143,154,46); };
    const auto hero=[&] { return region(715,360,68,106); };
    const auto visitor=[&] { return region(818,348,72,112); };
    render(0);
    const auto east=flags(),rest=hero(),clear=visitor(),roof=region(741,207,80,40);
    render(.4);
    require(east!=flags(),"Cloth flutters even before the first change of wind");
    render(1.4);
    require(rest!=hero() && clear==visitor(),"The hero plays an idle animation before the visit");
    const auto together=render(7.5);
    require(clear!=visitor() && rest!=hero(),"An ally reaches the hero and the hero turns to respond");
    require(together==render(7.5),"No new pose or visitor on a second draw of the same instant");
    render(10.3);
    require(east!=flags() && roof==region(741,207,80,40),"Only the flag strip changes when the wind turns");
    render(13.8);
    require(clear==visitor(),"The visitor leaves the path clear without trails");
}

void checkPanorama() {
    // At both extremes of the camera drift the entire viewport must be
    // covered, with room around the sun even on a 32:9 display.
    for (SDL_Point size : {SDL_Point{375,667},SDL_Point{1440,405}}) {
        Screen screen(size.x,size.y);
        Sunrise landscape(screen.renderer);
        for (double time : {7.5,12.5,16.36,49.09}) {
            SDL_SetRenderDrawColor(screen.renderer,255,0,255,255);
            SDL_RenderClear(screen.renderer);
            landscape.render(screen.renderer,size.x,size.y,time,GameSettings::High);
            SDL_RenderPresent(screen.renderer);
            int sun=0,rose=0;
            for (int y=0;y<size.y;++y) {
                const auto* row=static_cast<const Uint8*>(screen.image->pixels)+y*screen.image->pitch;
                for (int x=0;x<size.x;++x) {
                    const auto* p=row+x*4;
                    require(p[0]!=255 || p[1]!=0 || p[2]!=255,"No exposed background around the moving panorama");
                    if (y>size.y/2 && p[0]>175 && p[0]>p[1]*1.5f && p[2]>p[1]*1.1f) ++rose;
                    if (time>=16 && y<size.y/3 && p[0]>245 && p[1]>235 && p[2]>224) {
                        require(y>2 && x>2 && x<size.x-3,"The solar disc must clear the crop");
                        ++sun;
                    }
                }
            }
            if (time==7.5) require(rose>70,"Frame the hero during the first visit even at extreme aspect ratios");
            if (time>=16) require(sun>500,"Keep the sunrise visible in portrait and ultrawide");
        }
    }
}

void checkMenu(Screen& screen,const std::filesystem::path& dir) {
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    const auto draw=[&] { menu.render(60); return screen.sample(); };
    require(!menu.handlesEscape(),"Home lets the application handle quit");
    const auto home=draw();
    const auto sample=[&](int x,int y) {
        SDL_Color c{};
        require(SDL_ReadSurfacePixel(screen.image,x,y,&c.r,&c.g,&c.b,&c.a),"Read a title screen pixel");
        return c;
    };
    // At 960x540 the crest shows the 48px launcher portrait at double size.
    auto* badge=IMG_Load(getAssetPath("assets/morgenhain_icon.png").c_str());
    require(badge && badge->w==48 && badge->h==48,"Load the flower hero app icon");
    for (int y=0;y<badge->h;++y) for (int x=0;x<badge->w;++x) {
        SDL_Color pixel{};
        require(SDL_ReadSurfacePixel(badge,x,y,&pixel.r,&pixel.g,&pixel.b,&pixel.a),"Read icon pixel");
        if (!pixel.a) continue;
        const auto actual=sample(432+2*x,16+2*y);
        require(actual.r==pixel.r && actual.g==pixel.g && actual.b==pixel.b,
                "The title crest matches the app portrait without cropping or stretching");
    }
    SDL_DestroySurface(badge);
    const auto sun=sample(197,117), sky=sample(197,12);
    require(sun.r>235 && sun.g>220 && sky.b>sky.r && sky.r+100<sun.r,
            "The lit sky and sun are visible outside the title");
    // The title camera looks at the two teal flags and the flower hero
    // beside the path. Do not silently regress to the old village atlas.
    int flags=0,rose=0;
    for (int y=143;y<189;++y) for (int x=730;x<884;++x) {
        const auto c=sample(x,y);
        if (c.b>120 && c.g>110 && c.b>c.r*1.55f) ++flags;
    }
    for (int y=381;y<474;++y) for (int x=730;x<782;++x) {
        const auto c=sample(x,y);
        if (c.r>175 && c.r>c.g*1.5f && c.b>c.g*1.1f) ++rose;
    }
    require(flags>100 && rose>70,"The live village and hero textures reach the title screen");
    const auto water=[&] {
        unsigned hash=0;
        for (int y=330;y<530;y+=3) for (int x=177;x<280;x+=4) hash=hash*31+sample(x,y).r;
        return hash;
    };
    const auto still=water();
    require(home==draw() && still==water(),"Drawing again without a time step keeps the river steady");
    menu.update(.8);
    require(home!=draw() && water()!=still,"The valley and river animate on the home screen");
    sm.settings.quality=GameSettings::Balanced;
    const auto balanced=draw();
    menu.update(.2);
    require(balanced!=draw(),"Balanced graphics keeps the river moving");
    sm.settings.quality=GameSettings::High;
    click(menu,480,418,true);
    require(menu.handlesEscape() && draw()!=home,"Touch opens settings");
    key(menu,SDL_SCANCODE_RIGHT);
    require(sm.settings.quality==GameSettings::Economy,"Economy graphics preset");
    click(menu,291,302);
    key(menu,SDL_SCANCODE_SPACE);
    require(sm.settings.camera[0]==SDL_SCANCODE_W,"The hero's jump key stays reserved");
    key(menu,SDL_SCANCODE_K);
    require(sm.settings.camera[0]==SDL_SCANCODE_K && sm.settings.shortcuts[GameSettings::Barracks]==SDL_SCANCODE_W,
            "The camera and a village action exchange bindings");
    click(menu,352,466);
    require(sm.settings.shortcuts==GameSettings{}.shortcuts && sm.settings.camera==GameSettings{}.camera,
            "Standard restores both rows of keys");
    click(menu,480,112,true);
    require(sm.settings.language=="en" && std::string_view(i18n::tr("SPRACHE"))=="LANGUAGE",
            "Touch changes language immediately");
    require(i18n::format("{1} {0}",{"B","A"})=="A B" &&
            i18n::format("{0}",{"{1}","B"})=="{1}","Fallback messages can reorder values without recursion");
    require(std::string_view(i18n::tr(VillageTrade::contracts[0].goodsName(4)))=="GRAIN" &&
            std::string_view(i18n::tr(VillageTrade::contracts[1].goodsName(3)))=="WOOD",
            "The mill and sawmill keep the same goods name for larger loads");
    const auto& forge=VillageTrade::contracts[2];
    require(std::string_view(i18n::tr(forge.goodsName(1)))=="TOOL" &&
            std::string_view(i18n::tr(forge.goodsName(0)))=="TOOLS" &&
            std::string_view(i18n::tr(forge.goodsName(4)))=="TOOLS","Trade deliveries use the right unit");
    require(i18n::format("+{0},{1} ERZ/S",{"2","5"})=="+2.5 ORE/S" &&
            i18n::format("{0} GREIFT IN {1} AN",{"BRUMMFELS","90 S"})=="BRUMMFELS ATTACKS IN 90 S",
            "The HUD localizes rates and incoming raids");
    require(std::string_view(i18n::tr(FourthBeat{}.line().voice))=="THE FOURTH BEAT   PROLOGUE",
            "English is active in the chronicle");
    const auto english=draw();
    key(menu,SDL_SCANCODE_LEFT);
    require(sm.settings.language=="de" && draw()!=english,"Same settings focus renders different labels");
    key(menu,SDL_SCANCODE_RETURN);
    require(sm.settings.language=="en","Enter selects the next language");
    checkSliders(menu,sm.settings);
    require(sm.settings.language=="de" && std::string_view(i18n::tr("SPRACHE"))=="SPRACHE",
            "Defaults restore German on screen");
    click(menu,480,112);
    click(menu,352,112);
    click(menu,608,112);
    click(menu,312,210);
    click(menu,446,210,true);
    click(menu,716,210);
    draw();
    require(sample(262,206).g>140 && sample(350,206).g<100 && sample(640,206).g>140,
            "The volume tracks show filled and empty sections at the chosen values");
    key(menu,SDL_SCANCODE_HOME);
    draw();
    require(sample(640,206).g<100,"The effects track empties at zero");
    key(menu,SDL_SCANCODE_END);
    click(menu,291,302);
    key(menu,SDL_SCANCODE_I);
    constexpr std::array keys{SDL_SCANCODE_Y,SDL_SCANCODE_H,SDL_SCANCODE_T,SDL_SCANCODE_U,SDL_SCANCODE_1};
    for (int i=0;i<GameSettings::ShortcutCount;++i) {
        click(menu,280+100*i,380,i%2==0);
        key(menu,keys[i]);
    }
    click(menu,380,380);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(sm.settings.shortcuts==keys,"Touch, clicks and cancelling a rebind preserve all five choices");
    click(menu,608,456);
    require(!menu.handlesEscape(),"Done returns home");
    GameSettings saved;
    require(saved.load(dir) && saved.language=="en" && saved.fps==120 && saved.quality==GameSettings::Economy &&
        saved.volume==std::array{50,25,100} && saved.camera[0]==SDL_SCANCODE_I && saved.shortcuts==keys,
        "Restore graphics, volume and custom keys");
    const auto economy=draw(),quietWater=water();
    menu.update(.8);
    draw();
    require(quietWater==water(),"Low graphics keeps the water and camera still");
    CameraPan pan;
    Camera camera;
    SDL_Event e{};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_W;
    pan.handleEvent(e,saved.camera);
    require(!pan.update(camera,.05),"W has been released by the binding");
    e.key.scancode=SDL_SCANCODE_I;
    pan.handleEvent(e,saved.camera);
    require(pan.update(camera,.05) && camera.offsetY>0,"Remapped camera scrolls");
    require(saved.bind(1,SDL_SCANCODE_I) && saved.camera[0]==SDL_SCANCODE_A,"Duplicate keys are swapped");
    std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 60 70 50 30 4 4 7 8";
    require(!saved.load(dir) && saved.camera[1]==SDL_SCANCODE_I,"Corrupt key bindings leave settings untouched");
    std::ofstream(dir/"settings.txt")<<"SETTINGS2 1 60 70 50 30 26 4 22 7 5 14 10 13 26";
    require(!saved.load(dir) && saved.shortcuts==keys,"Reject a command that duplicates a saved camera key");
    std::ofstream(dir/"settings.txt")<<"SETTINGS1 1 60 70 50 30 12 4 22 7";
    require(saved.load(dir) && saved.camera[0]==SDL_SCANCODE_I && saved.shortcuts==GameSettings{}.shortcuts,
            "Older settings retain custom camera keys and inherit the default commands");
    require(saved.language=="de","Legacy settings default to German");
    const std::string values=" 1 60 70 50 30 26 4 22 7 5 14 10 13 16";
    std::ofstream(dir/"settings.txt")<<"SETTINGS2"<<values;
    require(saved.load(dir) && saved.language=="de" && saved.volume[1]==50,"Migrate shortcut settings");
    std::ofstream(dir/"settings.txt")<<"SETTINGS3"<<values<<" unknown";
    require(saved.load(dir) && saved.language=="de" && saved.volume[0]==70,"Unknown locale preserves the mix");
    std::ofstream(dir/"settings.txt")<<"SETTINGS3"<<values;
    require(!saved.load(dir),"Reject truncated settings");
    require(sm.settings.save(dir),"Overwrite an old settings file");
    {
        SceneManager reopened;
        reopened.villageDirectory=dir;
        require(reopened.settings.load(dir),"Load saved language on restart");
        i18n::select("de");
        StartMenu restored(screen.renderer,reopened);
        require(std::string_view(i18n::tr("SPRACHE"))=="LANGUAGE","The menu starts in the saved language");
        click(restored,480,418);
        key(restored,SDL_SCANCODE_DOWN);
        key(restored,SDL_SCANCODE_LEFT);
        key(restored,SDL_SCANCODE_ESCAPE);
        require(std::string_view(i18n::tr("SPRACHE"))=="SPRACHE" && saved.load(dir) && saved.language=="de" &&
                saved.shortcuts==keys,"Escape saves the switch back to German without resetting shortcuts");
        i18n::select(sm.settings.language);
    }
    click(menu,480,230);
    const auto empty=draw();
    require(menu.handlesEscape() && empty!=economy,"Singleplayer opens the world picker");
    const auto island=sample(460,189);
    require(island.g>150 && island.g>island.r && island.g>island.b,
            "The empty world picker displays the green island from the world icons");
    click(menu,372,466,true);
    typeText(menu,"Blue Hills");
    key(menu,SDL_SCANCODE_TAB);
    typeText(menu,"4294967296");
    key(menu,SDL_SCANCODE_RETURN);
    require(SoloWorld::list(dir).empty(),"Overflow must not create a world with the generated seed");
    typeText(menu,"4294967295");
    require(draw()!=empty,"The create screen shows the entered name and seed");
    key(menu,SDL_SCANCODE_RETURN);
    const auto created=SoloWorld::list(dir);
    require(created.size()==1 && created.front().name=="Blue Hills" && created.front().seed==4294967295u,
            "The named world and its seed persist before visiting any village");
    const auto single=draw();
    const auto slot=dir/created.front().folder();
    const auto finishVisit=[&] {
        require(menu.loading(),"Entering a region from singleplayer starts the loading screen");
        const auto start=SDL_GetTicks();
        while (menu.loading() && SDL_GetTicks()-start<10000) {
            menu.update(.04);
            draw();
            SDL_Delay(1);
        }
        require(!menu.loading(),"The first complete tactical frame is ready");
    };
    click(menu,410,270);
    finishVisit();
    key(menu,keys[GameSettings::Barracks]);
    draw();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape(),"Escape goes from roster to village to map to menu");
    const auto villages=[](const std::filesystem::path& folder) {
        std::set<std::filesystem::path> saves;
        for (const auto& file:std::filesystem::directory_iterator(folder))
            if (file.path().extension()==".sav") saves.insert(file.path());
        return saves;
    };
    const auto savedVillages=villages(slot);
    require(savedVillages.size()==1 && villages(dir).empty(),"Only the active world owns the new village");
    const auto contents=[](const std::filesystem::path& file) {
        std::ifstream in(file);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    const auto original=contents(*savedVillages.begin());
    const auto pin=std::stoull(savedVillages.begin()->stem().string().substr(8));
    const auto selected=WorldModel(created.front().seed).selectionAt(int(pin>>16&65535),int(pin&65535));
    require(selected.regionId()==pin &&
            original.starts_with("VILLAGE7 "+std::to_string(TileModel(selected).terrainSeed())+" "),
            "The normal map and its isometric save both use the entered seed");
    click(menu,480,230);
    draw();
    click(menu,594,122,true);
    char* copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="4294967295","Copy the world seed without the caption");
    SDL_free(copied);
    click(menu,710,122);
    typeText(menu,"New Name");
    key(menu,SDL_SCANCODE_RETURN);
    const auto renamed=SoloWorld::list(dir);
    require(renamed.size()==1 && renamed.front().name=="New Name" && renamed.front().seed==created.front().seed &&
            renamed.front().folder()==created.front().folder(),"Rename keeps seed and save path");
    click(menu,366,122,true);
    draw();
    click(menu,910,490,true); // Zum Dorf
    finishVisit();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape() && villages(slot)==savedVillages,"Reopening the saved village reuses the same region");
    require(contents(*savedVillages.begin()).starts_with(original.substr(0,original.find('\n'))),
            "Reopening a pin reconstructs the saved terrain seed");
    click(menu,480,230);
    click(menu,372,466);
    typeText(menu,"Twin");
    click(menu,646,248,true);
    click(menu,480,382,true);
    const auto twin=SoloWorld::list(dir);
    require(twin.size()==2 && twin.front().seed==created.front().seed && twin.front().id!=created.front().id,
            "Pasting a seed creates a separate world");
    draw();
    click(menu,410,270);
    finishVisit();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    const auto twinVillages=villages(dir/twin.front().folder());
    require(twinVillages.size()==1 && twinVillages.begin()->filename()==savedVillages.begin()->filename() &&
            contents(*twinVillages.begin()).starts_with(original.substr(0,original.find('\n'))),
            "A copied seed reproduces the same village in its own folder");
    const auto beforeStory=contents(*savedVillages.begin());
    sm.worldSeed=17;
    click(menu,480,346);
    draw();
    click(menu,910,490,true);
    finishVisit();
    for (int i=0;i<80;++i) menu.update(.05);
    draw();
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    const auto storySaves=villages(dir);
    require(storySaves.size()==1 && contents(*savedVillages.begin())==beforeStory,
            "Fixed story does not modify a custom solo world");
    const auto fixed=WorldModel(storySeed).selectionAt(MAP_WIDTH/2,MAP_HEIGHT/2);
    require(*storySaves.begin()==sm.villagePath(fixed.regionId()) &&
            contents(*storySaves.begin()).starts_with("VILLAGE7 "+std::to_string(fixed.regionId())+" "),
            "Story uses the original seed even when another map was selected");
    require(SoloWorld::list(dir).back().id==0,"Original shared saves stay accessible");
    std::ifstream shared(*storySaves.begin());
    const std::string data(std::istreambuf_iterator<char>(shared),{});
    require(data.find("PULSE1 ")!=std::string::npos,"Story choices belong to the existing village save");
    key(menu,SDL_SCANCODE_ESCAPE);
    std::set<unsigned> worlds;
    const char* demos[]{"demo-mira","demo-finn","demo-noa"};
    for (int i=0;i<3;++i) {
        click(menu,480,288);
        draw();
        click(menu,480,136.f+48*i);
        worlds.insert(draw());
        require(std::filesystem::is_directory(dir/demos[i]),"Each test world owns its saves");
        key(menu,SDL_SCANCODE_ESCAPE);
    }
    require(worlds.size()==3 && !worlds.contains(single),"Test worlds use three distinct maps");
}

void checkWorldPages(Screen& screen,const std::filesystem::path& root) {
    require(SoloWorld::parseSeed("0")==0 && !SoloWorld::parseSeed("-1") &&
            !SoloWorld::parseSeed("123x") && !SoloWorld::parseSeed(""),"Only whole unsigned seeds are valid");
    require(SoloWorld::display("M\xC3\xBChlental")=="MUEhlental","German names fit the pixel font");
    const auto dir=root/"multi";
    require(!SoloWorld::create(dir,"   ",0),"Reject a blank name");
    require(!SoloWorld::create(dir,"Bad\nname",0),"Reject control characters");
    for (unsigned i=0;i<6;++i) {
        const auto world=SoloWorld::create(dir,"Aue "+std::to_string(i),i);
        require(world && world->seed==i,"Create independent worlds including seed zero");
    }
    std::ofstream(dir/"worlds"/"4"/"world.txt")<<"WORLD1 -2\nInvalid\n";
    require(SoloWorld::list(dir).size()==5,"An invalid world file leaves the other worlds accessible");
    SceneManager sm;
    sm.villageDirectory=dir;
    StartMenu menu(screen.renderer,sm);
    click(menu,480,230);
    menu.render(60);
    click(menu,618,376,true);
    click(menu,594,122,true);
    char* copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="0","The last page includes the original seed zero");
    SDL_free(copied);
    click(menu,342,376);
    click(menu,594,122);
    copied=SDL_GetClipboardText();
    require(copied && std::string(copied)=="5","Previous returns to the newest slot");
    SDL_free(copied);
    click(menu,372,466);
    click(menu,538,248);
    key(menu,SDL_SCANCODE_ESCAPE);
    key(menu,SDL_SCANCODE_ESCAPE);
    require(!menu.handlesEscape() && SoloWorld::list(dir).size()==5,"Cancelling a random world writes nothing");
}

void checkReadingFont(Screen& screen) {
    Text text(2,{255,255,255,255},1,screen.renderer,Text::Reading);
    const auto sample=[&](const std::string& value) {
        SDL_SetRenderDrawColor(screen.renderer,0,0,0,255);
        SDL_RenderClear(screen.renderer);
        text.drawText(0,0,value,false);
        SDL_RenderPresent(screen.renderer);
        unsigned hash=0;
        for (int y=0;y<text.lineHeight();++y) for (int x=0;x<16;++x) {
            Uint8 r,g,b,a;
            require(SDL_ReadSurfacePixel(screen.image,x,y,&r,&g,&b,&a),"Read a glyph");
            hash=hash*31+r;
        }
        return hash;
    };
    require(sample("a")!=sample("A") && sample("0")!=sample("O") &&
            sample("I")!=sample("l") && sample("1")!=sample("I"),"Keep case, digits and letters distinct");
    require(text.labelHeight("Milla")==14 && text.labelHeight("Sprung")==18,
            "Leave room under the baseline for descenders");
    for (const char* locale:{"de","en"}) {
        i18n::select(locale);
        const auto check=[&](const StoryLine& line) {
            const std::string body=i18n::tr(line.words);
            const auto rows=text.wrap(body,356);
            require(rows.size()<=5,"A phone fits the translated dialogue at double size");
            std::string joined;
            for (const auto& row:rows) {
                require(text.measureTextWidth(row)<=356,"No word crosses the edge of the dialogue");
                if (!joined.empty()) joined+=' ';
                joined+=row;
            }
            require(joined==body,"Wrapping preserves every word");
        };
        for (int step=0;step<FourthBeat::Count;++step)
            check(FourthBeat{FourthBeat::Step(step)}.line());
        for (const auto& line:FourthBeat::machines) check(line);
        for (const auto& line:FourthBeat::fragments) check(line);
    }
    i18n::select("de");
}

void checkStory(Screen& screen,const std::filesystem::path& dir) {
    using T=FourthBeat;
    SceneManager sm;
    sm.villageDirectory=dir;
    sm.chronicle=SceneManager::Following;
    const Selection region{true,0,0,{}};
    const auto path=sm.villagePath(region.regionId());
    const auto read=[&] {
        std::ifstream in(path);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    const auto state=[&](T::Step expected) {
        const auto data=read();
        const auto start=data.find("PULSE1 ");
        require(start!=std::string::npos,"The village contains a chapter");
        std::istringstream in(data.substr(start));
        T saved;
        require(saved.read(in),"The saved chapter is valid");
        if (saved.step!=expected) std::fprintf(stderr,"Expected step %d, got %d at station %d\n",
                                               int(expected),int(saved.step),saved.station);
        require(saved.step==expected,"The expected chapter is saved with the village");
        return saved;
    };
    std::unique_ptr<TileScene> village;
    const auto visit=[&]() { village=std::make_unique<TileScene>(screen.renderer,sm,region); };
    const auto advance=[&](int choice=0) {
        if (choice) key(*village,SDL_SCANCODE_RIGHT);
        key(*village,SDL_SCANCODE_RETURN);
    };
    const auto tick=[&](int count) {
        for (int i=0;i<count;++i) village->update(.05);
    };
    const auto reach=[&] {
        if (!village->handlesEscape()) advance();
        for (int i=0;i<500 && !village->handlesEscape();++i) tick(1);
        require(village->handlesEscape(),"The village pathfinder reaches the next clue");
    };
    const auto knock=[&](bool touch=false) {
        tick(53);
        if (touch) click(*village,455,504,true);
        else key(*village,SDL_SCANCODE_SPACE);
        tick(15);
    };
    const auto wire=[&](std::initializer_list<int> turns) {
        for (int n:turns) {
            for (int j=0;j<n;++j) advance();
            key(*village,SDL_SCANCODE_RIGHT);
        }
        tick(15);
    };
    const auto draw=[&] {
        village->render(60);
        return screen.sample();
    };
    visit();
    const auto hud=VillagePanel::layout(960,540);
    const auto toggle=[&] {
        click(*village,hud.menu().x+10,hud.menu().y+10);
        draw();
        click(*village,hud.chronicle().x+20,hud.chronicle().y+15,true);
    };
    toggle();
    require(sm.chronicle==SceneManager::Hidden,"A village can hide its objectives");
    advance();
    require(!village->handlesEscape(),"Hidden hints do not intercept Enter");
    toggle();
    require(sm.chronicle==SceneManager::Following,"Resume the chronicle in the same scene");
    click(*village,480,470,true);
    require(!village->handlesEscape(),"The hero must reach the hall first");
    for (int i=0;i<100 && !village->handlesEscape();++i) tick(1);
    require(village->handlesEscape(),"Reaching the town hall starts the prologue automatically");
    const auto opening=draw();
    for (int i=0;i<10;++i) advance();
    require(village->handlesEscape(),"Pressing Enter cannot bypass the first beat");
    knock(true);
    state(T::Needle);
    const auto paused=read();
    SDL_Event focus{};
    focus.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    village->handleEvent(focus);
    tick(240);
    require(read()==paused,"An unfocused window cannot skip the rest of a film");
    focus.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
    village->handleEvent(focus);
    tick(50);
    key(*village,SDL_SCANCODE_B);
    key(*village,SDL_SCANCODE_ESCAPE);
    require(!village->handlesEscape() && draw()!=opening,"Escape closes the dialogue in the village");
    village.reset();
    require(read()==paused,"Reading freezes the village clock, orders and combat");
    sm.chronicle=SceneManager::Hidden;
    visit();
    village.reset();
    state(T::Needle);
    sm.chronicle=SceneManager::Following;
    visit();
    advance();
    tick(220);
    state(T::Order);
    require(!village->handlesEscape(),"The next clue requires the real marshal");
    // Select a group around the hall, then use the normal attack orders
    // and pathfinder. Opening the book alone must not skip the encounter.
    SDL_Event drag{};
    drag.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    drag.button.button=SDL_BUTTON_LEFT;
    drag.button.x=119;
    drag.button.y=110;
    village->handleEvent(drag);
    drag.type=SDL_EVENT_MOUSE_MOTION;
    drag.motion.x=756;
    drag.motion.y=427;
    village->handleEvent(drag);
    drag.type=SDL_EVENT_MOUSE_BUTTON_UP;
    drag.button.button=SDL_BUTTON_LEFT;
    drag.button.x=756;
    drag.button.y=427;
    village->handleEvent(drag);
    const auto meetBoss=[&] {
        advance();
        require(!village->handlesEscape(),"Scouting cannot skip a boss encounter");
        click(*village,480,249);
        for (int i=0;i<360 && !village->handlesEscape();++i) tick(1);
        require(village->handlesEscape(),"A squad approaching the boss unlocks its memory");
    };
    meetBoss();
    require(village->combatMusic(),"The beam brings in combat music");
    knock();
    state(T::Ray);
    advance();
    advance();
    state(T::Scar);
    require(draw()!=opening,"The first flashback leaves the glasshouse");
    advance();
    advance(1);
    state(T::Repeat);
    advance();
    knock();
    require(state(T::Truce).allies()==1,"The Marshal lays down his arms");
    advance();
    require(!village->handlesEscape(),"Return to the map to find Brummfels");
    meetBoss();
    advance();
    advance(1);
    state(T::Rattle);
    knock();
    require(state(T::Brother).allies()==2,"Brummfels calls off the second army");
    advance();
    state(T::Descent);
    reach();
    advance();
    state(T::Workshop);
    reach();
    const auto pump=draw();
    key(*village,SDL_SCANCODE_SPACE);
    SDL_Event release{};
    release.type=SDL_EVENT_KEY_UP;
    release.key.scancode=SDL_SCANCODE_SPACE;
    tick(6);
    village->handleEvent(release);
    require(state(T::Workshop).found()==0,"Releasing the brake early cannot recover a fragment");
    key(*village,SDL_SCANCODE_SPACE);
    tick(39);
    require(draw()!=pump,"Brake pressure builds while holding");
    village->handleEvent(release);
    tick(15);
    require(state(T::Memory).memories==2,"The mine reveals the steam pump before other machines");
    key(*village,SDL_SCANCODE_ESCAPE);
    village.reset();
    visit();
    advance();
    advance();
    require(state(T::Workshop).found()==1,"Resume a memory without duplicating its fragment");
    for (int i=0;i<3;++i) {
        reach();
        draw();
        // Inspect the checkpoint of the machine we actually reached, in any order.
        SDL_Event save{};
        save.type=SDL_EVENT_WINDOW_FOCUS_LOST;
        village->handleEvent(save);
        save.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
        village->handleEvent(save);
        const auto station=state(T::Workshop).station;
        if (station==0) {
            click(*village,808,146,true);
            key(*village,SDL_SCANCODE_RIGHT);
            wire({1,1,1});
        } else if (station==2) wire({1,2,1,2,1,0});
        else {
            require(station==3,"Only the tape recorder is left");
            tick(76);
            advance();
            require(state(T::Workshop).found()==i+1,"Forward playback repeats the clue");
            tick(76);
            click(*village,602,505,true);
            key(*village,SDL_SCANCODE_2);
            key(*village,SDL_SCANCODE_4);
            key(*village,SDL_SCANCODE_1);
            tick(15);
        }
        require(state(T::Memory).found()==i+2,"A new site contributes exactly one fragment");
        advance();
    }
    require(state(T::Workshop).found()==4,"Four village sites unlock the generator");
    reach();
    advance();
    state(T::Door);
    for (auto next:{T::Record,T::Hands,T::Revision,T::Brake,T::Watch,T::Flood,T::Valley,T::Consent}) {
        advance();
        state(next);
        if (next==T::Watch || next==T::Consent) {
            require(!village->handlesEscape(),"The radio call moves between the real tower and the depot");
            reach();
        }
    }
    const auto consent=draw();
    advance();
    state(T::Refusal);
    tick(24);
    require(draw()!=consent,"The writing machine completes the player's refusal");
    key(*village,SDL_SCANCODE_ESCAPE);
    village.reset();
    visit();
    advance();
    advance();
    state(T::Wheel);
    advance();
    state(T::Slip);
    advance();
    advance(1);
    advance(1);
    state(T::Short);
    advance();
    advance();
    advance();
    state(T::Loop);
    advance();
    advance(1);
    state(T::Latch);
    const auto latch=read();
    draw();
    wire({1,2,2,1,2,2});
    state(T::Gate);
    advance();
    state(T::Choice);
    const auto choice=read();
    advance(1);
    state(T::Silence);
    const auto silence=draw();
    village.reset();
    for (const auto size:{SDL_Point{375,667},SDL_Point{1440,405}}) {
        Screen other(size.x,size.y);
        std::ofstream(path)<<latch;
        village=std::make_unique<TileScene>(other.renderer,sm,region);
        advance();
        village->render(60);
        const auto unlit=other.sample();
        const bool phone=size.x==375;
        click(*village,phone?217:940,phone?214:109);
        village->render(60);
        require(unlit!=other.sample(),"The first elbow responds inside the portrait and ultrawide stage");
        key(*village,SDL_SCANCODE_RIGHT);
        wire({2,2,1,2,2});
        state(T::Gate);
        village.reset();
    }
    std::ofstream(path)<<choice;
    visit();
    advance();
    advance();
    state(T::Beacon);
    require(draw()!=silence,"Broadcast and disconnect have different endings");
    advance(1);
    require(!state(T::Wake).memories && !village->handlesEscape(),"Replay resets just the story");
    require(read().substr(0,read().find("PULSE1"))==choice.substr(0,choice.find("PULSE1")),
            "The ending preserves buildings, villagers, combat and time");
    village.reset();

    // An old independent story checkpoint may be adopted explicitly.
    const auto legacy=dir/"story";
    std::filesystem::create_directories(legacy);
    const auto older=legacy/path.filename();
    std::ofstream(older)<<paused.substr(0,paused.find("PULSE1"));
    std::ofstream(legacy/"pulse.txt")<<"PULSE1 13 0 0\n";
    require(sm.villagePath(0)==path,"A legacy field never shadows an existing singleplayer village");
    sm.chronicle=SceneManager::Following;
    std::filesystem::remove(path);
    require(sm.villagePath(0)==older,"An old free-world village is still reachable");
    visit();
    advance();
    advance();
    village.reset();
    std::ifstream imported(older);
    const std::string contents(std::istreambuf_iterator<char>(imported),{});
    require(contents.find("PULSE1 13 0 0")!=std::string::npos,"The legacy chapter can continue in the existing village");
    require(!std::filesystem::exists(path),"Continuing a legacy village does not create a second village");
    // Leaving the line blank has its own saved response and still needs the manual brake.
    T blank{T::Consent,T::complete,T::generator};
    blank.choose(1);
    std::stringstream save;
    blank.write(save);
    T safe;
    require(safe.read(save) && safe.step==T::Blank,"Resume the forged signature after declining to write");
    safe.choose(0);
    require(safe.step==T::Wheel && safe.memories==T::complete,"Silence also leads to the brake with all memories");
    for (const auto& [id,original]:{std::pair{16,T::Door},{17,T::Record},{18,T::Wheel},
                                   {24,T::Choice},{25,T::Beacon},{26,T::Silence}}) {
        std::istringstream old("PULSE1 "+std::to_string(id)+" 4 15");
        require(safe.read(old) && safe.step==original,"Old checkpoints keep their meanings");
    }
    safe={};
    for (const auto& data:{"PULSE1 99 0 0","PULSE1 0 2 0","PULSE1 0 0 17","BAD 0 0 0"}) {
        std::istringstream input(data);
        require(!safe.read(input) && safe.step==T::Wake,"Invalid story checkpoints never index past scene data");
    }
}

struct Orders final : Scene {
    int clicks=0,commands=0,hovers=0,wheels=0,leaves=0;
    void handleEvent(SDL_Event& event) override {
        if (event.type==SDL_EVENT_MOUSE_MOTION && event.motion.x>158 && event.motion.x<162 &&
            event.motion.y>88 && event.motion.y<92) ++hovers;
        if (event.type==SDL_EVENT_MOUSE_WHEEL && event.wheel.y>0 && event.wheel.mouse_x>158 &&
            event.wheel.mouse_x<162 && event.wheel.mouse_y>88 && event.wheel.mouse_y<92) ++wheels;
        if (event.type==SDL_EVENT_WINDOW_MOUSE_LEAVE) ++leaves;
        if (event.type==SDL_EVENT_MOUSE_BUTTON_UP && event.button.x>158 && event.button.x<162 &&
            event.button.y>88 && event.button.y<92) ++clicks;
        if (event.type==SDL_EVENT_KEY_DOWN) {
            require(event.key.scancode==SDL_SCANCODE_L,"The host receives its own key for the guest command");
            ++commands;
        }
    }
    void update(double) override {}
    void render(double) override {}
};

void checkLan() {
    Screen host(320,180),guest(480,360);
    SceneManager game;
    auto orders=std::make_unique<Orders>();
    const auto* received=orders.get();
    game.setScene(std::move(orders));
    LanSession server;
    require(server.host(0),"Bind a dynamic test port");
    auto peer=std::make_unique<LanSession>();
    GameSettings guestSettings;
    require(guestSettings.bind(4+GameSettings::Village,SDL_SCANCODE_V) &&
            game.settings.bind(4+GameSettings::Village,SDL_SCANCODE_L),"Host and guest have different village bindings");
    require(guestSettings.bind(0,SDL_SCANCODE_I),"Set a guest-only camera binding");
    require(!peer->join("127.0.0.1:65536") && !peer->join("not-an-address") &&
        !peer->join("127.0.0.1:0"),"Invalid endpoints are rejected");
    const auto target=server.address();
    require(peer->join("127.0.0.1"+target.substr(target.find(':'))),"Start a loopback connection");
    bool combat=false;
    const auto wait=[&](auto condition,const char* why) {
        const auto start=SDL_GetTicks();
        while (!condition() && SDL_GetTicks()-start<5000) {
            server.poll(&game,320,180);
            if (peer) {
                peer->poll(nullptr,480,360);
                if (peer->state()==LanSession::Playing) {
                    server.publish(host.renderer,combat);
                    peer->display(guest.renderer,480,360);
                    SDL_RenderPresent(guest.renderer);
                }
            }
            SDL_Delay(1);
        }
        require(condition(),why);
    };
    wait([&]{return server.state()==LanSession::Request;},"Host is asked before entering");
    require(peer->state()==LanSession::Waiting,"Joining needs consent");
    SDL_SetRenderDrawColor(host.renderer,230,0,45,255);
    SDL_RenderClear(host.renderer);
    server.approve();
    const auto red=[&] {
        Uint8 r=0,g,b,a;
        SDL_ReadSurfacePixel(guest.image,240,180,&r,&g,&b,&a);
        return r;
    };
    wait([&]{return red()>220;},"First frame reaches a differently sized guest");
    require(!peer->combatMusic(),"The guest starts with village music");
    combat=true;
    wait([&]{return peer->combatMusic();},"The guest receives the attack cue even on an unchanged screen");
    combat=false;
    wait([&]{return !peer->combatMusic();},"The host can return the guest to village music");
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button=SDL_BUTTON_LEFT;
    e.button.x=240; e.button.y=180;
    peer->control(e,480,360,guestSettings);
    e.type=SDL_EVENT_MOUSE_BUTTON_UP;
    peer->control(e,480,360,guestSettings);
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_F11;
    peer->control(e,480,360,guestSettings);
    e.key.scancode=SDL_SCANCODE_G;
    peer->control(e,480,360,guestSettings);
    e.key.scancode=SDL_SCANCODE_V;
    e.key.mod=SDL_KMOD_CTRL;
    peer->control(e,480,360,guestSettings);
    e.key.mod=SDL_KMOD_NONE;
    peer->control(e,480,360,guestSettings);
    wait([&]{return received->clicks==1 && received->commands==1;},"Map a guest click and the village hotkey");
    e={};
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.x=240; e.motion.y=180;
    for (int i=0;i<500;++i) peer->control(e,480,360,guestSettings);
    wait([&]{return received->hovers==1;},"Guest hover reaches the host without clicking");
    e.motion.y=5;
    peer->control(e,480,360,guestSettings);
    wait([&]{return received->leaves==1;},"Entering a letterbox margin clears the hover");
    e={};
    e.type=SDL_EVENT_MOUSE_WHEEL;
    e.wheel.y=1; e.wheel.mouse_x=240; e.wheel.mouse_y=180;
    peer->control(e,480,360,guestSettings);
    wait([&]{return received->wheels==1;},"Wheel zoom uses the guest pointer");
    require(received->hovers==1 && received->clicks==1,"Mouse movement is coalesced and never clicks");
    CameraPan pan;
    Camera camera;
    e={};
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_I;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==1;},"Guest camera moves using its own bindings");
    require(pan.update(camera,.05,game.guestPan) && camera.offsetY>0,"Host applies the guest direction");
    e.type=SDL_EVENT_KEY_UP;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==0;},"Releasing the guest key stops camera movement");
    e.type=SDL_EVENT_KEY_DOWN;
    e.key.scancode=SDL_SCANCODE_A;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==2;},"A second guest direction reaches the host");
    e.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    peer->control(e,480,360,guestSettings);
    wait([&]{return game.guestPan==0;},"Guest focus loss cannot leave the shared camera moving");
    SDL_SetRenderDrawColor(host.renderer,32,220,63,255);
    SDL_FRect patch{157,87,6,6};
    SDL_RenderFillRect(host.renderer,&patch);
    wait([&]{return red()<60;},"Changed spans reach the guest");
    peer.reset();
    wait([&]{return server.state()==LanSession::Failed;},"Host detects guest disconnect");
}
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,"dummy");
    require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
    const auto dir=std::filesystem::temp_directory_path()/("morgenhain-menu-"+std::to_string(SDL_GetPerformanceCounter()));
    require(std::filesystem::create_directory(dir),"Isolate all test profiles");
    {
        Screen screen(960,540);
        checkPanorama();
        checkMenuVisitors();
        checkMenu(screen,dir);
        checkWorldPages(screen,dir);
        checkReadingFont(screen);
        checkStory(screen,dir);
        checkLan();
    }
    std::filesystem::remove_all(dir);
    SDL_Quit();
    std::puts("Menu, profiles, key bindings, graphics and LAN controls passed.");
}
