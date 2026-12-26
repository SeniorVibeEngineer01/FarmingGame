#include "region_load.h"
#include "game/i18n/language.h"

namespace {
float smooth(float t) {
    t=std::clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}
}

RegionLoad::RegionLoad(SDL_Renderer* renderer,Selection site,size_t index,bool added)
    : index(index),added(added),renderer(renderer),site(site),
      art(FigureAnimations::load(renderer,"assets/journey.png"),SDL_DestroyTexture) {}

RegionLoad::~RegionLoad() {
    // Cancelling or quitting before handoff must never overwrite a village.
    if (village) village->villageSave.clear();
}

std::unique_ptr<TileScene> RegionLoad::update(SceneManager& scenes,double dt) {
    const float step=float(std::clamp(dt,0.,.05));
    elapsed+=step;
    if (stage==Buildings) {
        const auto deadline=SDL_GetTicksNS()+6000000;
        do {
            const float before=sheets.progress();
            if (sheets.advance(renderer)) { stage=Village; break; }
            if (sheets.progress()==before) break; // Decoder is still working.
        } while (SDL_GetTicksNS()<deadline);
        goal=.32f*sheets.progress();
    } else if (stage==Village && !showMap()) {
        village=std::make_unique<TileScene>(renderer,scenes,site,&sheets);
        goal=.39f;
        stage=Layout;
    } else if (stage==Layout) {
        village->populateVillage();
        if (scenes.chronicle==SceneManager::Following && village->storyFrame && !village->tale &&
            !village->finished()) {
            int w,h;
            SDL_GetRenderOutputSize(renderer,&w,&h);
            village->followStory(w,h);
        } else village->showOverview();
        goal=.47f;
        stage=Ground;
    } else if (stage==Ground) {
        int w,h;
        SDL_GetRenderOutputSize(renderer,&w,&h);
        if (w<=0 || h<=0) return {};
        if (village->overview) village->fitOverview(w,h);
        village->tileRenderer.light.sky=village->dayCycle.light();
        auto& c=village->camera;
        const float fraction=village->finished()?1.f:village->tileRenderer.prepareGround(c.zoom,c.offsetX,c.offsetY,w,h);
        goal=std::max(goal,.47f+.25f*fraction);
        if (fraction>=1) stage=village->finished()?FirstFrame:Figures;
    } else if (stage==Ready && progress>=1) {
        reveal+=step;
        if (reveal>=fadeOut) return std::move(village);
    }
    progress=std::min(goal,progress+step*2.35f);
    return {};
}

// Neither scene advances during a fade. Reuse its last frame until a resize.
void RegionLoad::drawCached(const std::function<void()>& paint) {
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (!snapshot || snapshot->w!=w || snapshot->h!=h) {
        snapshot.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,w,h));
        auto* prior=SDL_GetRenderTarget(renderer);
        if (!snapshot || !SDL_SetRenderTarget(renderer,snapshot.get())) {
            snapshot.reset();
            return paint();
        }
        SDL_SetTextureBlendMode(snapshot.get(),SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(renderer,19,27,40,255);
        SDL_RenderClear(renderer);
        paint();
        SDL_SetRenderTarget(renderer,prior);
    }
    SDL_RenderTexture(renderer,snapshot.get(),nullptr,nullptr);
}

void RegionLoad::render(double fps) {
    // Warm up lazily loaded unit textures behind the opaque curtain. No
    // combat, autosaves or simulation ticks run until the map hands over.
    int w,h;
    SDL_GetRenderOutputSize(renderer,&w,&h);
    if (!showMap() && stage!=Ready) snapshot.reset();
    if (stage==Figures) {
        const float fraction=village->renderVillage(w,h,&warmIndex);
        goal=.72f+.24f*fraction;
        if (fraction>=1) stage=FirstFrame;
    } else if (stage==FirstFrame || reveal>0) {
        drawCached([&]{ village->render(fps); });
        stage=Ready;
        goal=1;
    }
    const float entering=elapsed/fadeIn, leaving=reveal/fadeOut;
    const auto veil=Uint8(std::round(255*smooth(entering)*(1-smooth(leaving))));
    const auto alpha=Uint8(std::round(255*smooth((entering-.28f)/.72f)*(1-smooth(leaving/.62f))));
    SDL_BlendMode blend;
    SDL_GetRenderDrawBlendMode(renderer,&blend);
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer,16,28,52,veil);
    if (veil==255) SDL_RenderClear(renderer);
    else SDL_RenderFillRect(renderer,nullptr);
    const float scale=std::max(.5f,std::floor(std::min(w/182.f,h/152.f)));
    const float cx=std::floor(w*.5f), cy=std::floor(h*.5f);
    if (art) {
        SDL_SetTextureAlphaMod(art.get(),alpha);
        const auto draw=[&](SDL_FRect source,float x,float y) {
            const SDL_FRect bounds{std::round(cx+x*scale),std::round(cy+y*scale),source.w*scale,source.h*scale};
            SDL_RenderTexture(renderer,art.get(),&source,&bounds);
        };
        const int frame=int(std::fmod(elapsed,1.12f)/.07f)%16;
        draw({float(frame%4*112),float(frame/4*58),112,58},-56,-47);
        draw({0,232,128,12},-64,28);
        const auto fill=std::round(116*progress);
        if (fill>0) draw({128,236,fill,4},-58,32);
    }
    const auto label=[&](int size,float y,const std::string& value,SDL_Color color) {
        Text text(size,color,1,renderer);
        text.drawText(std::round(cx-text.measureTextWidth(value)*.5f),std::round(cy+y*scale),value,false);
    };
    label(std::max(1,int(scale)),17,i18n::tr("GEBIET WIRD GELADEN"),{255,226,154,alpha});
    label(std::max(1,int(scale*.7f)),44,std::to_string(site.x/PIXEL_SIZE)+" / "+
          std::to_string(site.y/PIXEL_SIZE),{161,191,211,alpha});
    SDL_SetRenderDrawBlendMode(renderer,blend);
}
