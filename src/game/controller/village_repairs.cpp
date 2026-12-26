#include "tile_scene.h"
#include "game/i18n/language.h"
#include "engine/ui/text.h"
#include <limits>

using U=VillageUpgrades;

void TileScene::showRepairNotice(const std::string& message) {
    repairNotice=message;
    noticeTime=3;
}

SDL_FPoint TileScene::workerFoot(SDL_FPoint position) {
    const auto p=projectFoot(position);
    return {p.x*camera.zoom+camera.offsetX,p.y*camera.zoom+camera.offsetY};
}

std::optional<std::size_t> TileScene::builderAt(SDL_FPoint screen) {
    std::optional<std::size_t> hit;
    float best=std::numeric_limits<float>::max();
    const float s=camera.zoom;
    for (std::size_t i=0;i<builders.size();++i) {
        const auto foot=workerFoot(builders[i].position);
        const float dx=std::abs(screen.x-foot.x),dy=std::abs(screen.y-foot.y+17*s);
        if (dx>std::max(9.f,14*s) || dy>std::max(9.f,18*s)) continue;
        const float distance=std::hypot(dx,dy);
        if (distance<best) {
            hit=i;
            best=distance;
        }
    }
    return hit;
}

bool TileScene::handleRepairClick(SDL_FPoint screen) {
    const float s=camera.zoom;
    // Ruins have only a low rubble sprite. Keep them clickable, even if a
    // standing building or a repair worker partially covers the target.
    int slot=-1;
    float best=std::numeric_limits<float>::max();
    for (const auto& building : bases.buildings) {
        if (building.enemy) continue;
        const auto foot=workerFoot(building.foot);
        const int index=buildingSlot(building);
        const auto [life,limit]=upgrades.health({U::Village,index});
        const auto box=life ? campArt.spriteBounds(building.kind,false,foot,2*s) :
            SDL_FRect{foot.x-32*s,foot.y-20*s,64*s,40*s};
        if (!SDL_PointInRectFloat(&screen,&box)) continue;
        if (life==limit) continue;
        const float distance=std::hypot(screen.x-foot.x,screen.y-(box.y+box.h/2));
        if (distance<best) {
            slot=index;
            best=distance;
        }
    }
    if (slot<0) return false;
    bool assigned=false;
    for (auto it=selected.lower_bound(firstBuilder());it!=selected.end();++it)
        if (builders[*it-firstBuilder()].assign(slot,upgrades,tileModel)) assigned=true;
    if (assigned) showRepairNotice(i18n::tr("REPARATUR   ")+upgrades.name({U::Village,slot}));
    else showRepairNotice(i18n::tr("KEIN FREIER LANDWEG"));
    return true;
}

bool TileScene::handleTreeClick(SDL_FPoint projected) {
    const auto tree=tileRenderer.treeAt(projected);
    if (!tree) return false;
    bool started=false;
    for (auto it=selected.lower_bound(firstBuilder());it!=selected.end();++it)
        if (builders[*it-firstBuilder()].fell(tree->id,tileModel)) started=true;
    showRepairNotice(started ? i18n::tr("BAUM WIRD GEFAELLT") : i18n::tr("KEIN FREIER LANDWEG"));
    return true;
}

void TileScene::markTree(const TileModel::Tree& tree) {
    const auto foot=workerFoot(tree.foot);
    const float s=std::clamp(camera.zoom,1.f,1.8f);
    // Keep the target above the two worker selection arrows at the trunk.
    const float top=foot.y-46*camera.zoom-(panel.placement?0:14*s);
    const SDL_FRect src{0,16,15,10},dst{foot.x-7.5f*s,top-10*s,15*s,10*s};
    SDL_RenderTexture(renderer,commandArt.get(),&src,&dst);
}

void TileScene::updateBuilders(float elapsed) {
    noticeTime=std::max(0.f,noticeTime-elapsed);
    for (auto& worker:builders) {
        const int treeId=worker.treeId;
        const auto result=worker.update(elapsed,upgrades,skeleton,tileModel,player->getFootPosition(),defenders);
        if (result==VillageBuilder::Felled) {
            const auto foot=projectFoot(TileModel::tileToWorld(treeId%TILE_SIZE,treeId/TILE_SIZE));
            tileRenderer.invalidateFoliage({foot.x-32,foot.y-54,64,62});
            if (proposal && proposal->blocker && proposal->blocker->id==treeId) proposal.reset();
            showRepairNotice(supplies.storeWood() ? i18n::tr("BAUM GEFAELLT   +1 HOLZ") : i18n::tr("BAUM GEFAELLT   HOLZLAGER VOLL"));
        }
        if (result==VillageBuilder::Completed) showRepairNotice(i18n::tr("REPARATUR ABGESCHLOSSEN"));
        if (result==VillageBuilder::Obstructed) showRepairNotice(i18n::tr("BAUWEG BLOCKIERT"));
        if (result==VillageBuilder::Unsafe && noticeTime<=0)
            showRepairNotice(i18n::tr("WIEDERAUFBAU WARTET AUF FREIES FELD"));
    }
}

void TileScene::drawBuilder(std::size_t index) {
    const auto& worker=builders[index];
    const auto foot=workerFoot(worker.position);
    if (!panel.upgrading && selected.contains(firstBuilder()+index)) drawSelection(foot);
    const bool chopping=worker.motion==VillageBuilder::Chopping;
    const int row=chopping ? int(worker.red) : (worker.red ? 3 : 0)+worker.motion;
    const int cell=8*row+worker.cel();
    auto* art=chopping ? axeArt.get() : builderArt.get();
    if (art) FigureAnimations::drawCell(renderer,art,cell,8,48,48,{24,42},foot,
        camera.zoom,worker.left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE);
}

void TileScene::drawBuilderTools(int w,int h) {
    for (const auto& worker:builders)
        if (worker.treeId>=0)
            if (const auto tree=tileModel.tree(worker.treeId)) markTree(*tree);
    if (noticeTime<=0) return;
    const auto& message=repairNotice;
    Text text(2,{250,238,208,255},1,renderer);
    if (text.measureTextWidth(message)>w-32) text.setScale(1);
    const float width=static_cast<float>(text.measureTextWidth(message));
    const SDL_FRect box{(w-width)/2-10,std::max(56.f,h-124.f),width+20,26};
    SDL_SetRenderDrawColor(renderer,22,28,47,255);
    SDL_RenderFillRect(renderer,&box);
    text.drawText(box.x+10,box.y+(box.h-text.lineHeight())/2,message,false);
}
