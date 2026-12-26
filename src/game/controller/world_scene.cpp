#include "world_scene.h"
#include "game/i18n/language.h"
#include "map_camera.h"
#include "scene_factory.h"
#include "tutorial.h"
#include "region_load.h"
#include <charconv>
#include <fstream>

namespace {
int readAlert(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::string version;
    std::uint64_t id;
    int count,alert;
    if (in>>version>>id>>count && (version=="VILLAGE4" || version=="VILLAGE5" || version=="VILLAGE6" || version=="VILLAGE7") && in>>alert && alert>=0 && alert<=2) return alert;
    return 0;
}
}

std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes) {
    return std::make_unique<WorldScene>(renderer, scenes);
}

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm)
    : renderer(r),
      sceneManager(sm),
      worldModel(sm.worldSeed),
      worldView(renderer, worldModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer)
{
    int w,h;
    SDL_GetRenderOutputSize(r,&w,&h);
    const MapViewport view{w,h};
    camera.zoom=view.worldMinimum();
    view.limitWorld(camera);
    // Only active saves are destinations. Archives and interrupted writes stay off the map.
    auto latest=std::filesystem::file_time_type::min();
    const auto scan=[&](const std::filesystem::path& directory) {
        const bool chooseLatest=!last;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(directory,ec),end; !ec && it!=end; it.increment(ec)) {
            const auto file=it->path().filename().string();
            if (!file.starts_with("village-") || !file.ends_with(".sav") || file.size()<=12) continue;
            std::uint64_t id;
            const auto stop=file.data()+file.size()-4;
            const auto result=std::from_chars(file.data()+8,stop,id);
            if (result.ec!=std::errc{} || result.ptr!=stop) continue;
            // Use the original color as well as coordinates, including legacy village-0.
            const Selection site{true,int(id>>16&65535),int(id&65535),
                WorldModel::unpackColor(static_cast<std::uint32_t>(id>>32)),sm.worldSeed};
            if (!inBounds(site.x,site.y) || sm.villagePath(id)!=it->path()) continue;
            regions.push_back({site,it->path(),readAlert(it->path())});
            std::error_code error;
            const auto saved=it->last_write_time(error);
            if (chooseLatest && !error && saved>latest) { last=regions.size()-1; latest=saved; }
        }
    };
    if (!sm.villageDirectory.empty()) {
        scan(sm.villageDirectory);
        if (sm.chronicle!=SceneManager::Disabled) scan(sm.villageDirectory/"story");
    }
    ui.addButton(i18n::tr("ZUM DORF"), [this] {
        if (last) visit(*last);
        else openRegion({MAP_WIDTH/2,MAP_HEIGHT/2});
    });
    ui.addButton(i18n::tr("TUTORIAL"), [this] {
        tutorial=std::make_unique<Tutorial>(renderer,worldModel,camera,sceneManager.settings);
    });
    if (sm.menuEnabled) ui.addButton(i18n::tr("MENUE"),[this] { sceneManager.menuRequested=true; });
}

WorldScene::~WorldScene() = default;

void WorldScene::openRegion(Point point) {
    float nearest=14.f;
    std::optional<std::size_t> match;
    for (std::size_t i=0;i<regions.size();++i) {
        const auto& site=regions[i].site;
        const float gap=std::hypot(float(point.x-site.x),float(point.y-site.y))*camera.zoom;
        if (gap<nearest) { nearest=gap; match=i; }
    }
    if (match) return visit(*match);
    if (!inBounds(point.x,point.y)) return;
    const auto site=worldModel.selectionAt(point.x,point.y);
    const auto id=site.regionId();
    regions.push_back({site,sceneManager.villagePath(id)});
    visit(regions.size()-1,true);
}

void WorldScene::visit(std::size_t index,bool added) {
    auto site=regions[index].site;
    // Keep existing LAN and demo villages on their original generator.
    if (sceneManager.menuEnabled && sceneManager.chronicle==SceneManager::Disabled)
        site.worldSeed=storySeed;
    journey=std::make_unique<RegionLoad>(renderer,site,index,added);
}

void WorldScene::handleEvent(SDL_Event& event) {
    if (journey) {
        if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode==SDL_SCANCODE_ESCAPE) {
            if (journey->added) regions.pop_back();
            journey.reset();
        }
        return;
    }
    if (tutorial) {
        if (tutorial->handleEvent(event)) tutorial.reset();
        return;
    }
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    // Let the finger events handle taps and panning.
    if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        && event.button.which == SDL_TOUCH_MOUSEID) return;
    if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID) return;

    const MapViewport view{winW,winH};
    switch (event.type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event,view.worldMinimum());
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            if (const auto tap = mouse.handleTouch(event,winW,winH,view.worldMinimum())) {
                const auto worldPos = camera.screenToWorld(tap->screenX, tap->screenY);
                openRegion(worldPos);
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            mouse.handleMouseDown(event);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            mouse.calculateMotionOffset(event);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            auto click = mouse.handleMouseRelease(event);
            if (click.has_value()) {
                const Point worldPos = camera.screenToWorld(click->screenX, click->screenY);
                openRegion(worldPos);
            }
            break;
        }
        default:
            break;
    }
    view.limitWorld(camera);
}

void WorldScene::update(double dt) {
    if (journey) {
        if (auto village=journey->update(sceneManager,dt)) {
            last=journey->index;
            const auto& site=regions[*last].site;
            worldModel.selectTile(site.x,site.y);
            returning=true;
            journey.reset();
            sceneManager.enterScene(std::move(village));
        }
        return;
    }
    if (tutorial) {
        tutorial->update(dt,worldView);
        return;
    }
    keyboard.update();
    if (sceneManager.settings.quality!=GameSettings::Economy)
        worldView.update(sceneManager.settings.quality==GameSettings::Balanced ? dt*.5 : dt);
}

SDL_FPoint WorldScene::captureFrame(double progress, double dt) {
    capturing = true;
    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    // Keep the map's logical pixels the same size throughout the pan.
    const float fit = std::max(static_cast<float>(width) / MAP_WIDTH,
                               static_cast<float>(height) / MAP_HEIGHT);
    camera.zoom = std::ceil(1.15f * fit * PIXEL_SIZE) / PIXEL_SIZE;
    const float eased = static_cast<float>(progress * progress * (3.0 - 2.0 * progress));
    camera.offsetX = -(MAP_WIDTH * camera.zoom - width) * (0.15f + 0.7f * eased);
    camera.offsetY = -(MAP_HEIGHT * camera.zoom - height) * (0.35f + 0.3f * eased);
    update(dt);
    return camera.snapCaptureOffset();
}

void WorldScene::render(double fps) {
    if (!journey) return renderMap(fps);
    if (journey->showMap()) journey->drawCached([&]{ renderMap(fps); });
    journey->render(fps);
}

void WorldScene::renderMap(double fps) {
    if (tutorial) {
        tutorial->render(worldView);
        return;
    }
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (!capturing) MapViewport{w,h}.limitWorld(camera);
    worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
    if (capturing) return;
    if (returning && last && !sceneManager.villageDirectory.empty()) {
        auto& current=regions[*last];
        current.alert=readAlert(current.path);
        returning=false;
    }
    int alerts=0;
    for (const auto& [site,path,alert]:regions) {
        const SDL_FPoint p{site.x*camera.zoom+camera.offsetX,site.y*camera.zoom+camera.offsetY};
        FigureAnimations::drawCell(renderer,pins.get(),0,7,12,12,{6,6},p,2,SDL_FLIP_NONE);
        if (alert) {
            ++alerts;
            FigureAnimations::drawCell(renderer,pins.get(),alert==1?5:6,7,12,12,{6,6},
                                       {p.x+12,p.y-10},2,SDL_FLIP_NONE);
        }
    }
    Text label(w>=550?2:1,{255,226,154,255},1,renderer);
    const auto title=sceneManager.worldName.empty() ? std::string(i18n::tr("WELTKARTE   /   ")) :
        sceneManager.worldName+"   /   ";
    label.drawText(20,20,title+std::to_string(regions.size())+(regions.size()==1?i18n::tr(" GEBIET"):i18n::tr(" GEBIETE")),true,{22,28,47,238},10);
    label.setColor({238,246,221,255});
    label.drawText(20,50,regions.empty() ? i18n::tr("FELD WAEHLEN UND LAGE ANSEHEN") :
        i18n::tr("HAUS BESUCHEN ODER NEUES FELD WAEHLEN"),true,{22,28,47,218},10);
    if (sceneManager.chronicle==SceneManager::Following) {
        label.setColor({119,228,190,255});
        label.drawText(20,80,i18n::tr("DER VIERTE SCHLAG   /   BUCH IM DORF OEFFNEN"),true,{22,28,47,218},10);
    }
    if (alerts) {
        label.setColor({255,204,101,255});
        label.drawText(20,h-30,i18n::tr("PFEIL  ANGRIFF     !  RATHAUS GEFALLEN"),true,{22,28,47,238},10);
    }
    ui.render(fps,std::max(550,w-115));
}
