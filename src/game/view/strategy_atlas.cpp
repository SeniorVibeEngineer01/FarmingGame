#include "strategy_atlas.h"
#include "strategy_sprites.h"
#include "village_levels_art.h"
#include "engine/view/swim_sprites.h"
#include "engine/view/camera.h"
#include "game/model/tile_model.h"

namespace StrategySprites {

static SDL_Texture* bake(SDL_Renderer* renderer, const Sprite& sprite, std::span<const Accent> details, bool enemy) {
    auto* surface = SDL_CreateSurface(sprite.width * 2, sprite.height * 2, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return nullptr;
    SDL_ClearSurface(surface,0,0,0,0);
    const auto packedColor = [&](char value) {
        const auto c = color(value,enemy);
        return SDL_MapSurfaceRGBA(surface,c.r,c.g,c.b,c.a);
    };
    for (int y = 0; y < sprite.height; ++y) {
        const auto row = sprite.rows[y];
        for (std::size_t x = 0; x < row.size(); ++x) {
            if (row[x] == '.') continue;
            const SDL_Rect point{static_cast<int>(x)*2,y*2,2,2};
            SDL_FillSurfaceRect(surface,&point,packedColor(row[x]));
        }
    }
    for (const auto& detail : details) {
        const auto row = sprite.rows[detail.y];
        const auto packed = packedColor(detail.color);
        for (int x = detail.x; x < detail.x + detail.length && x < static_cast<int>(row.size()); ++x) {
            if (row[x] == '.') continue;
            for (int quarter = 0; quarter < 4; ++quarter) {
                if (!(detail.quarters & (1u << quarter))) continue;
                const SDL_Rect point{x*2+quarter%2,detail.y*2+quarter/2,1,1};
                SDL_FillSurfaceRect(surface,&point,packed);
            }
        }
    }
    auto* texture = SDL_CreateTextureFromSurface(renderer,surface);
    SDL_DestroySurface(surface);
    if (texture) {
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
    }
    return texture;
}

static SDL_Texture* loadCracks(SDL_Renderer* renderer, const char* name) {
    const auto path = getAssetPath(name);
    auto* texture = IMG_LoadTexture(renderer, path.c_str());
    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    }
    return texture;
}

static Uint8 corruptionAlpha() {
    // The ink-black fractures fade in briefly, then retreat into the blossom.
    const float phase = static_cast<float>(SDL_GetTicks() % 2800);
    return static_cast<Uint8>(255.0f * std::clamp(1.0f - std::abs(phase - 1400.0f) / 650.0f, 0.0f, 1.0f));
}

static int attackArtwork(const UnitMotion& motion) {
    return motion.attackSeed ? static_cast<int>((motion.attackSeed-1)%3) : std::clamp(motion.attackVariant,0,2);
}

// Combat phase 0.5 is the hit. Preserve the relative frame times on either side of it.
static float hitPhase(float phase, float contact) {
    return phase < 0.5f ? 2*phase*contact : std::lerp(contact,1.0f,2*phase-1);
}

static float hitPhase(float phase, const RosterSprites::Clip& clip, int frame) {
    const auto middle = (clip.ends[frame-1]+clip.ends[frame])*0.5f;
    return hitPhase(phase,middle/clip.duration());
}

static float campPhase(float phase, int column, int variant) {
    using namespace RosterSprites;
    // The five view angles of each move share a timeline.
    static constexpr std::array sheets{&RosterSprites::worker,&RosterSprites::blade,&RosterSprites::shield,
        &RosterSprites::spark,&RosterSprites::guard,&RosterSprites::archer,&RosterSprites::enemy_worker,&RosterSprites::marshal};
    static constexpr int contacts[][3]{
        {9,8,13}, {7,7,10}, {7,8,10}, {9,11,9}, {7,10,9}, {8,9,14}, {7,10,12}, {10,10,12}
    };
    if (variant>=3) return hitPhase(phase,eclipse.clips[variant-3],variant==3?23:27);
    return hitPhase(phase,sheets[column]->clips[5+variant],contacts[column][variant]);
}

void Atlas::drawShot(SDL_Renderer* renderer, RosterSprites::Pose pose, SDL_FPoint anchor, SDL_FPoint origin,
                     SDL_FPoint contact, float scale, const UnitMotion& motion, bool beam) const {
    if (!shots) shots.reset(FigureAnimations::load(renderer,RosterSprites::volley.path));
    if (!shots || scale<=0) return;
    const auto& clip = RosterSprites::volley.clips.at(pose.index);
    const int frame = clip.frame(pose.phase);
    const bool mirror = (motion.heading.x<0) != (contact.x<0);
    const auto flip = mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
    // At recoil the left column of the salvo cell belongs to the dragonfly's
    // wing. The three body sheets now include it, so keep it out of the shot.
    const int inset=pose.index==RosterSprites::dragonflyShots+1 && frame>=43 && frame<=45 ? 1 : 0;
    const SDL_FRect src{static_cast<float>(frame%clip.columns*clip.width+inset),
                        static_cast<float>(clip.top+frame/clip.columns*clip.height),
                        static_cast<float>(clip.width-inset),static_cast<float>(clip.height)};
    const SDL_FPoint pivot{static_cast<float>(clip.pivotX-inset),static_cast<float>(clip.pivotY)};
    if (!motion.attackTarget || contact.x==0) {
        const auto point=motion.attackTarget.value_or(anchor);
        const SDL_FRect dst{std::round(point.x-(mirror ? src.w-pivot.x : pivot.x)*scale),
                            std::round(point.y-pivot.y*scale),src.w*scale,src.h*scale};
        SDL_RenderTextureRotated(renderer,shots.get(),&src,&dst,0,nullptr,flip);
        return;
    }

    // Orient the effect about its muzzle. Extend continuous beams, but translate loose projectiles
    // along the authored path so a long shot doesn't stretch a round fireball into an oval.
    const float sign = mirror ? -1.0f : 1.0f;
    const SDL_FPoint from{anchor.x+sign*origin.x*scale,anchor.y+origin.y*scale};
    const SDL_FPoint aim{motion.attackTarget->x-from.x,motion.attackTarget->y-from.y};
    const SDL_FPoint art{sign*(contact.x-origin.x)*scale,(contact.y-origin.y)*scale};
    const float distance = std::hypot(aim.x,aim.y);
    const float stretch = beam ? std::max(0.18f,std::sqrt(std::max(0.0f,distance*distance-art.y*art.y))/std::abs(art.x))
                               : std::clamp(distance/std::hypot(art.x,art.y),0.7f,1.0f);
    const float angle = std::atan2(aim.y,aim.x)-std::atan2(art.y,art.x*stretch);
    const float travel = std::clamp((motion.phase-0.27f)/0.23f,0.0f,1.0f);
    const float correction = travel*(distance-std::hypot(art.x*stretch,art.y))/std::max(1.0f,distance);
    const float x=pivot.x+origin.x;
    const SDL_FPoint center{(mirror ? src.w-x : x)*scale*stretch,(pivot.y+origin.y)*scale};
    const SDL_FRect dst{std::round(from.x+aim.x*correction-center.x),std::round(from.y+aim.y*correction-center.y),
                        src.w*scale*stretch,src.h*scale};
    SDL_RenderTextureRotated(renderer,shots.get(),&src,&dst,angle*180/SDL_PI_F,&center,flip);
}

static void drawImpact(SDL_Renderer* renderer, const UnitMotion& motion, float scale,
                       const FigureAnimations::LevelImpact& art) {
    if (motion.missed || !motion.attackTarget || motion.phase<0.5f || motion.phase>0.61f) return;
    const auto target=*motion.attackTarget;
    const float progress=std::max(0.0f,(motion.phase-0.5f)/0.11f);
    if (art.draw(renderer,target,scale,motion.level,progress,false)) return;
    const float radius=(3+progress*6)*scale;
    SDL_SetRenderDrawColor(renderer,255,197,86,255);
    for (float dx : {-1.0f,1.0f}) for (float dy : {-1.0f,1.0f})
        FigureAnimations::pixelLine(renderer,{target.x+dx*radius,target.y+dy*radius},
            {target.x+dx*(radius+scale),target.y+dy*(radius+scale)},1,scale);
    if (progress<0.6f) {
        SDL_SetRenderDrawColor(renderer,255,249,203,255);
        FigureAnimations::pixelLine(renderer,target,target,3,scale);
    }
}

static void drawArrows(SDL_Renderer* renderer, const UnitMotion& motion, SDL_FPoint foot, float scale, int variant) {
    if (!motion.attackTarget || motion.phase<0.3f || motion.phase>0.5f) return;
    const auto target=*motion.attackTarget;
    const float travel=(motion.phase-0.3f)*5;
    const SDL_FPoint start{foot.x,foot.y-16*scale};
    const float dx=target.x-start.x,dy=target.y-start.y;
    const float length=std::max(1.0f,std::hypot(dx,dy));
    const float arc=4*travel*(1-travel)*scale;
    const int spread=variant==0?0:1;
    for (int i=-spread;i<=spread;++i) {
        const float side=i*9*arc, height=variant==2 ? 31*arc : 0;
        const SDL_FPoint head{start.x+travel*dx-side*dy/length,start.y+travel*dy+side*dx/length-height};
        const float vx=dx, vy=dy+(variant==2 ? 124*(2*travel-1)*scale : 0);
        const float size=10*scale/std::max(1.0f,std::hypot(vx,vy));
        const SDL_FPoint tail{head.x-vx*size,head.y-vy*size};
        SDL_SetRenderDrawColor(renderer,52,35,49,255);
        FigureAnimations::pixelLine(renderer,tail,head,3,scale);
        SDL_SetRenderDrawColor(renderer,255,215,132,255);
        FigureAnimations::pixelLine(renderer,tail,head,1,scale);
        SDL_SetRenderDrawColor(renderer,242,255,204,255);
        FigureAnimations::pixelLine(renderer,head,head,2,scale);
    }
}

// On fractional zooms, sampling the same edge from different atlas columns
// can round to different texels. Separate the eight phases once at load time
// so every frame, including the shadow, uses identical texture coordinates.
namespace {
constexpr std::array buildingFiles{"assets/village_builder_hut.png","assets/village_motion.png","assets/village_posts.png","assets/village_depot.png"};
constexpr std::array columnWidths{72,174,64,81};
}

bool Atlas::BuildingFrames::upload(SDL_Renderer* renderer,SDL_Surface* sheet,int columnWidth,int index) {
    const int count=static_cast<int>(frames.size());
    if (!sheet || sheet->w%(count*columnWidth)!=0) return false;
    const int width=sheet->w/count;
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> page{
        SDL_CreateSurface(width,sheet->h,SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface};
    if (!page || !SDL_SetSurfaceBlendMode(sheet,SDL_BLENDMODE_NONE)) return false;
    for (int x=0;x<width;x+=columnWidth) {
        const SDL_Rect src{x*count+index*columnWidth,0,columnWidth,sheet->h};
        const SDL_Rect dst{x,0,columnWidth,sheet->h};
        if (!SDL_BlitSurface(sheet,&src,page.get(),&dst)) return false;
    }
    auto& frame=frames[index];
    frame.reset(SDL_CreateTextureFromSurface(renderer,page.get()));
    if (!frame) return false;
    SDL_SetTextureBlendMode(frame.get(),SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(frame.get(),SDL_SCALEMODE_NEAREST);
    return true;
}

void Atlas::BuildingFrames::load(SDL_Renderer* renderer,const char* path,int columnWidth) {
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{IMG_Load(getAssetPath(path).c_str()),SDL_DestroySurface};
    for (int i=0;i<int(frames.size());++i) if (!upload(renderer,sheet.get(),columnWidth,i)) {
        SDL_Log("Invalid building sheet %s: %s",path,SDL_GetError());
        frames={};
        break;
    }
}

Atlas::Preparation::Preparation() {
    // Resolve patch paths on the main thread. The worker owns only CPU surfaces.
    std::array<std::string,buildingFiles.size()> paths;
    for (size_t i=0;i<paths.size();++i) paths[i]=getAssetPath(buildingFiles[i]);
    pending=std::async(std::launch::async | std::launch::deferred,[paths] {
        std::array<Surface,buildingFiles.size()> decoded;
        for (size_t i=0;i<paths.size();++i)
            decoded[i].reset(IMG_Load(paths[i].c_str()),SDL_DestroySurface);
        return decoded;
    });
}

bool Atlas::Preparation::advance(SDL_Renderer* renderer) {
    if (pending.valid()) {
        if (pending.wait_for(std::chrono::seconds(0))==std::future_status::timeout) return false;
        sheets=pending.get();
    }
    const int count=int(groups[0].frames.size());
    if (uploaded>=int(groups.size())*count) return true;
    const int group=uploaded/count;
    if (!groups[group].upload(renderer,sheets[group].get(),columnWidths[group],uploaded%count)) {
        SDL_Log("Invalid building sheet %s: %s",buildingFiles[group],SDL_GetError());
        groups[group]={};
        uploaded=(group+1)*count;
    } else ++uploaded;
    if (uploaded%count==0) sheets[group].reset();
    return uploaded==int(groups.size())*count;
}

SDL_Texture* Atlas::BuildingFrames::at(double seconds) const {
    return frames[VillageLevelsArt::frame(seconds)].get();
}

Atlas::Atlas(SDL_Renderer* renderer, int onlyKind, Preparation* prepared) : onlyKind(onlyKind),
    gestures(renderer,false,onlyKind<0 || (onlyKind>=StrategyCampaign::Worker && onlyKind<=StrategyCampaign::DarkMarshal)) {
    if (prepared) {
        builderHut=std::move(prepared->groups[0]);
        buildings=std::move(prepared->groups[1]);
        posts=std::move(prepared->groups[2]);
        depot=std::move(prepared->groups[3]);
    } else {
        if (onlyKind<0 || onlyKind==StrategyCampaign::BuilderHut)
            builderHut.load(renderer,buildingFiles[0],columnWidths[0]);
        if (onlyKind<=StrategyCampaign::Tower) buildings.load(renderer,buildingFiles[1],columnWidths[1]);
        if (onlyKind<0) posts.load(renderer,buildingFiles[2],columnWidths[2]);
        if (onlyKind<0 || onlyKind==StrategyCampaign::Depot) depot.load(renderer,buildingFiles[3],columnWidths[3]);
    }
    if (onlyKind<0 || onlyKind==StrategyCampaign::Hall || onlyKind==StrategyCampaign::Tower ||
        onlyKind==StrategyCampaign::BuilderHut) {
        auto* frame=buildings.at(0) ? buildings.at(0) : builderHut.at(0);
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet{
            IMG_Load(getAssetPath("assets/village_wind.png").c_str()),SDL_DestroySurface};
        if (frame && sheet && sheet->w==816 && sheet->h==1914)
            flags.reset(SDL_ConvertSurface(sheet.get(),frame->format));
    }
    if (builderHut.at(0)) hutSmoke.reset(FigureAnimations::load(renderer,"assets/village_hut_smoke.png"));
    if (onlyKind<0 || onlyKind==StrategyCampaign::Wall || onlyKind==StrategyCampaign::Tower)
        walls=FigureAnimations::load(renderer,"assets/village_walls.png");
    healthBars=FigureAnimations::load(renderer,"assets/health_bars.png");
    if (onlyKind<0 || onlyKind==StrategyCampaign::Scout) {
        scout=FigureAnimations::load(renderer,"assets/character_animation.png");
        scoutSide=FigureAnimations::load(renderer,"assets/scout_side_idle.png");
        scoutAttack=FigureAnimations::load(renderer,"assets/scout_combat.png");
    }
    if (onlyKind < 0 || onlyKind == StrategyCampaign::DarkMarshal) {
        marshalCracks = loadCracks(renderer, "assets/marshal_cracks_native.png");
        marshalSwimCracks = loadCracks(renderer, "assets/marshal_swim_cracks_native.png");
        marshalVines = loadCracks(renderer, "assets/marshal_vines.png");
    }
    for (std::size_t faction = 0; faction < textures.size(); ++faction) {
        for (std::size_t kind = 0; kind < sprites.size(); ++kind) {
            if (onlyKind >= 0 && static_cast<int>(kind) != onlyKind) continue;
            if (kind > StrategyCampaign::Depot || (kind <= StrategyCampaign::Tower && buildings.at(0)) ||
                (kind==StrategyCampaign::Depot && depot.at(0))) continue;
            const auto unitKind = static_cast<StrategyCampaign::Kind>(kind);
            textures[faction][kind] = bake(renderer, design(unitKind, faction != 0), accents[unitKind], faction != 0);
        }
    }
}

Atlas::~Atlas() {
    if (scout) SDL_DestroyTexture(scout);
    if (scoutSide) SDL_DestroyTexture(scoutSide);
    if (scoutAttack) SDL_DestroyTexture(scoutAttack);
    if (walls) SDL_DestroyTexture(walls);
    if (healthBars) SDL_DestroyTexture(healthBars);
    if (marshalCracks) SDL_DestroyTexture(marshalCracks);
    if (marshalSwimCracks) SDL_DestroyTexture(marshalSwimCracks);
    if (marshalVines) SDL_DestroyTexture(marshalVines);
    for (const auto& faction : textures)
        for (auto* texture : faction) if (texture) SDL_DestroyTexture(texture);
}

void Atlas::flushHealth(SDL_Renderer* renderer) {
    deferBars=false;
    for (const auto& bar:bars)
        drawHealth(renderer,bar.bottom,bar.zoom,bar.health,bar.capacity,bar.tone);
    bars.clear();
}

void Atlas::drawHealth(SDL_Renderer* renderer, SDL_FPoint bottom, float zoom, int health, int capacity,
                       HealthTone tone) const {
    if (!healthBars || zoom<=0 || health<=0 || capacity<=0) return;
    if (deferBars) {
        bars.push_back({bottom,zoom,health,capacity,tone});
        return;
    }
    // Keep the ornament on whole pixels. At map scale use the small, plain
    // version so the display never hides the unit it belongs to.
    const bool small=zoom<0.75f;
    const float scale=std::clamp(zoom,0.35f,4.0f);
    const float pixel=std::max(1.0f,std::floor(scale+0.35f));
    const float height=small ? 4.0f : 9.0f;
    const float left=small ? 1.0f : 10*pixel;
    const float right=small ? 1.0f : 4*pixel;
    // Village combat counts individual hits. The campaign uses continuous HP.
    const bool segmented=capacity<=10 && !small;
    const float units=capacity>10 ? 25.0f : static_cast<float>(capacity*(capacity>6 ? 4 : 5));
    const float width=std::max(10.f,std::round((units+(small ? 10 : 0))*scale)-pixel);
    const float x=std::round(bottom.x-(left+width+right)*0.5f);
    const float y=std::round(bottom.y)-height*pixel;
    const auto strip=[&](int column, int columns, float offset, float length) {
        if (length<=0) return;
        const SDL_FRect src{static_cast<float>(column),9.0f*static_cast<int>(tone),
                            static_cast<float>(columns),height};
        const SDL_FRect dst{x+offset,y,length,height*pixel};
        SDL_RenderTexture(renderer,healthBars,&src,&dst);
    };
    const float filled=health>=capacity ? width :
        std::clamp(std::round(width*health/capacity),1.0f,width-1);
    // The full-size row packs the heart, empty and full strips, divider and cap.
    // The last three columns hold the compact outline, empty and full strips.
    strip(small ? 17 : 0,small ? 1 : 10,0,left);
    strip(small ? 19 : 11,1,left,filled);
    strip(small ? 18 : 10,1,left+filled,width-filled);
    strip(small ? 17 : 13,small ? 1 : 4,left+width,right);
    if (segmented) {
        for (int i=1;i<capacity;++i)
            strip(12,1,left+std::round((width+pixel)*i/capacity)-pixel,pixel);
    }
}

void Atlas::drawVines(SDL_Renderer* renderer, SDL_FPoint foot, float zoom, float progress) const {
    if (!marshalVines || zoom <= 0) return;
    constexpr float cell = 48.0f;
    const auto frame = std::min(6, static_cast<int>(std::clamp(progress,0.0f,1.0f)*7));
    const float scale = 1.15f * zoom;
    const SDL_FRect source{frame*cell,0,cell,cell};
    const SDL_FRect target{std::round(foot.x-24*scale),std::round(foot.y-36*scale),cell*scale,cell*scale};
    SDL_RenderTexture(renderer,marshalVines,&source,&target);
}

SDL_FRect Atlas::spriteBounds(StrategyCampaign::Kind kind, bool enemy, SDL_FPoint foot, float pixelSize, TroopLook look) const {
    if (kind==StrategyCampaign::BuilderHut)
        return {foot.x-18*pixelSize,foot.y-30*pixelSize,36*pixelSize,30*pixelSize};
    if (kind==StrategyCampaign::Wall)
        return {foot.x-16*pixelSize,foot.y-32*pixelSize,32*pixelSize,42*pixelSize};
    if (look==TroopLook::Brummfels) {
        const float scale=pixelSize/2;
        return {foot.x-31*scale,foot.y-66*scale,62*scale,69*scale};
    }
    if (StrategyCampaign::extraFighter(kind)) {
        const float scale=pixelSize/2;
        const float width=kind==StrategyCampaign::Scout?44:kind==StrategyCampaign::Bee?56:64;
        const float height=kind==StrategyCampaign::Scout?56:kind==StrategyCampaign::Bee?56:66;
        return {foot.x-width*scale/2,foot.y-height*scale,width*scale,height*scale};
    }
    if (kind>=StrategyCampaign::Hall && kind<=StrategyCampaign::Tower) {
        const auto& cell=VillageLevelsArt::cells[kind];
        const float zoom=pixelSize/2;
        // The odd-width mine has a central pixel column shared with the track raster.
        const float pivot=std::floor(cell.w/2);
        return {foot.x-pivot*zoom,foot.y-cell.h*zoom,cell.w*zoom,cell.h*zoom};
    }
    if (kind==StrategyCampaign::Depot) {
        const float zoom=pixelSize/2;
        return {foot.x-40*zoom,foot.y-68*zoom,81*zoom,68*zoom};
    }
    if (kind == StrategyCampaign::DarkMarshal) pixelSize *= 1.45f;
    if (unitColumn(kind, enemy) < 0) return bounds(design(kind, enemy), foot, pixelSize);
    const float size = 24.0f * pixelSize;
    return {foot.x - size / 2.0f, foot.y - size, size, size};
}

// Patch only the rows containing cloth. Both the projected shadow and the
// building use the same frame and native texel boundaries at every zoom.
SDL_Texture* Atlas::windFrame(StrategyCampaign::Kind kind,bool enemy,int level) const {
    using C=StrategyCampaign;
    const bool hut=kind==C::BuilderHut;
    auto* texture=(hut ? builderHut : buildings).at(idleClock);
    if (!texture || !flags || !BuildingLevels::valid(level)) return texture;

    // Identical roof strips are shared by consecutive levels. Each of the
    // three banks in the MCP sheet contains 22 halls, 6 towers and 2 huts.
    SDL_Rect dst;
    int row,slot;
    if (kind==C::Hall) {
        const auto strip=VillageLevelsArt::hallFlag(level,enemy,0);
        dst={174*enemy,156*(level-1),strip.w,strip.h};
        row=strip.y;
        slot=level-1+20*enemy;
    } else if (kind==C::Tower && level<=4) {
        dst={104+174*enemy,156*(level-1)+8,68,22};
        row=22*(22+std::max(0,level-2)+3*enemy);
        slot=40+level-1+4*enemy;
    } else if (hut && level>=15) {
        dst={0,60*(level-1),72,11};
        row=28*22+(level>15 ? 11 : 0);
        slot=48+level-15;
    } else return texture;

    const int phase=VillageLevelsArt::frame(idleClock);
    const int pose=VillageLevelsArt::flagFrame(windSeconds.value_or(idleClock));
    auto& last=flagPoses[phase][slot];
    if (last!=pose+1) {
        const int y=row+638*(pose/8),x=102*(pose%8);
        const auto* pixels=static_cast<const Uint8*>(flags->pixels)+y*flags->pitch+x*SDL_BYTESPERPIXEL(flags->format);
        if (SDL_UpdateTexture(texture,&dst,pixels,flags->pitch)) last=static_cast<Uint8>(pose+1);
    }
    return texture;
}

SDL_Texture* Atlas::buildingArt(StrategyCampaign::Kind kind, bool enemy, int rank, SDL_FRect& source) const {
    if (kind==StrategyCampaign::BuilderHut) {
        source={0,60.f*(rank-1),72,60};
        return windFrame(kind,enemy,rank);
    }
    if (kind==StrategyCampaign::Wall) {
        const int index=BuildingLevels::valid(rank) ? rank-1 : 20;
        source={64.f*(index%7),84.f*(index/7),64,84};
        return walls;
    }
    if (kind==StrategyCampaign::Depot && depot.at(idleClock)) {
        source={enemy?81.f:0.f,68.f*(BuildingLevels::valid(rank)?rank-1:0),81,68};
        return depot.at(idleClock);
    }
    if (auto* texture=windFrame(kind,enemy,rank); texture && kind <= StrategyCampaign::Tower) {
        source=VillageLevelsArt::source(kind,enemy,rank);
        return texture;
    }
    auto* texture = textures[enemy][kind];
    if (texture) source = {0,0,static_cast<float>(texture->w),static_cast<float>(texture->h)};
    return texture;
}

void Atlas::drawPost(SDL_Renderer* renderer, int index, int rank, SDL_FPoint foot, float scale, SDL_Color tint) const {
    auto* postTexture=posts.at(idleClock);
    if (!postTexture || index<0 || index>=3 || !BuildingLevels::valid(rank)) return;
    const int cell=(rank-1)*3+index;
    FigureAnimations::drawCell(renderer,postTexture,cell,2,64,64,{32,60},foot,scale/2,SDL_FLIP_NONE,tint);
}

void Atlas::drawBuildingShadow(SDL_Renderer* renderer, TileModel& terrain, const Camera& camera,
                               StrategyCampaign::Kind kind, bool enemy, SDL_FPoint ground, int rank, Daylight sky) const {
    if ((!StrategyCampaign::structure(kind) && kind!=StrategyCampaign::Wall && kind!=StrategyCampaign::BuilderHut) || (onlyKind>=0 && onlyKind!=kind)) return;
    SDL_FRect source{};
    auto* texture=buildingArt(kind,enemy,rank,source);
    if (!texture) return;

    const float s=camera.zoom, base=terrain.getElevationAtWorld(ground.x,ground.y);
    const SDL_FPoint foot{std::round(ground.x*s+camera.offsetX),std::round((ground.y-base)*s+camera.offsetY)};
    const auto box=spriteBounds(kind,enemy,{},2);
    // The roof moves with the sun, the near edge stays pinned to the plinth.
    const auto cast=sky.cast;
    constexpr int cols=4, rows=2;
    std::array<SDL_Vertex,(cols+1)*(rows+1)> vertices{};
    std::array<int,cols*rows*6> indices{};
    int count=0;
    for (int j=0;j<=rows;++j) for (int i=0;i<=cols;++i) {
        const float u=static_cast<float>(i)/cols, t=static_cast<float>(j)/rows;
        const float height=t*box.h;
        const float x=(u-0.5f)*box.w;
        // The plinth recedes on both sides of the front corner. Follow it
        // near the ground so the projected walls meet the entire foundation.
        const float rise=std::abs(x)*0.34f;
        const float y=-4-rise*(1-t);
        const float level=terrain.getElevationAtWorld(ground.x+x+cast.x*height,ground.y+y+cast.y*height);
        // Keep the near edge attached to the sprite. A higher slope catches the light sooner.
        const float drop=(base-level)*t;
        const float travel=height+drop;
        const int k=j*(cols+1)+i;
        vertices[k]={{foot.x+(x+cast.x*travel)*s,foot.y+(y+cast.y*travel+drop)*s},
                     {0,0,0,sky.strength*(0.32f-0.10f*t)},
                     {(source.x+u*source.w)/texture->w,(source.y+(1-t)*source.h)/texture->h}};
        if (i<cols && j<rows)
            for (int offset : {0,1,cols+2,0,cols+2,cols+1}) indices[count++]=k+offset;
    }
    SDL_RenderGeometry(renderer,texture,vertices.data(),static_cast<int>(vertices.size()),indices.data(),count);

    // Dark contact at the plinth fades quickly across the ground, like the troop shadows.
    constexpr SDL_FPoint rim[]{{-1,0},{-0.66f,-0.65f},{0,-1},{0.66f,-0.65f},
                               {1,0},{0.66f,0.65f},{0,1},{-0.66f,0.65f}};
    const float cx=foot.x;
    const float cy=foot.y-9*s;
    vertices[0]={{cx,cy},{0.04f,0.07f,0.06f,0.72f},{}};
    count=0;
    for (int i=0;i<8;++i) {
        vertices[i+1]={{cx+rim[i].x*box.w*0.52f*s,cy+rim[i].y*17*s},{0.04f,0.07f,0.06f,0},{}};
        for (int index : {0,i+1,(i+1)%8+1}) indices[count++]=index;
    }
    SDL_BlendMode previous;
    SDL_GetRenderDrawBlendMode(renderer,&previous);
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer,nullptr,vertices.data(),9,indices.data(),count);
    SDL_SetRenderDrawBlendMode(renderer,previous);
}

// The smoke has its own 32-frame cycle and fades upwards. Only the hut casts a shadow.
static void drawHutSmoke(SDL_Renderer* renderer, SDL_Texture* smoke, int frame, int level,
                         SDL_FPoint foot, float scale, SDL_Color tint) {
    // The vent sits at (54,9) in the 72x60 hut, two pixels higher under the gold cap.
    // Match drawCell's rounded origin even when the camera is between integer zooms.
    const float x=std::round(foot.x-36*scale)+std::round(46*scale);
    const float rim=std::round(foot.y-60*scale)+std::round((level>=14?7:9)*scale);
    const float y=rim-std::round(31*scale), size=std::round(32*scale);
    const float u=(frame%8)/8.f, v=(frame/8)/4.f;
    const SDL_FColor high{tint.r/255.f,tint.g/255.f,tint.b/255.f,0};
    const SDL_FColor low{high.r,high.g,high.b,.58f*tint.a/255.f};
    const SDL_Vertex quad[]={
        {{x,y},high,{u,v}}, {{x+size,y},high,{u+.125f,v}},
        {{x+size,y+size},low,{u+.125f,v+.25f}}, {{x,y+size},low,{u,v+.25f}}
    };
    constexpr int indices[]{0,1,2,0,2,3};
    SDL_RenderGeometry(renderer,smoke,quad,4,indices,6);
}

void Atlas::draw(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot, float pixelSize,
                 SDL_Color tint, UnitMotion motion) const {
    if (onlyKind >= 0 && entity.kind != onlyKind) return;
    if (entity.kind==StrategyCampaign::BuilderHut) {
        if (hutSmoke) {
            const int frame=(static_cast<int>(idleClock*10)+entity.id*13)%32;
            drawHutSmoke(renderer,hutSmoke.get(),frame,motion.level,foot,pixelSize/2,tint);
        }
        if (auto* hut=windFrame(entity.kind,false,motion.level)) FigureAnimations::drawCell(renderer,hut,
            motion.level-1,1,72,60,{36,60},foot,pixelSize/2,SDL_FLIP_NONE,tint);
        return;
    }
    if (entity.kind==StrategyCampaign::Wall || (entity.kind==StrategyCampaign::Tower && !motion.level)) {
        if (walls) FigureAnimations::drawCell(renderer,walls,motion.level ? motion.level-1 : 20,
            7,64,84,{32,64},foot,pixelSize/2,SDL_FLIP_NONE,tint);
        return;
    }
    if (motion.look==TroopLook::Brummfels) {
        using namespace RosterSprites;
        const auto elapsed=motion.idleSeconds>=0 ? motion.idleSeconds : idleClock+entity.id*0.17f;
        auto pose=idle(std::span(brummfels.clips).first<5>(),elapsed,IdleBase::LoopFirst);
        if (motion.clip==UnitClip::Attack || motion.clip==UnitClip::Spin) pose={5,motion.phase};
        else if (motion.clip==UnitClip::Walk) pose={6,motion.phase};
        else if (motion.clip==UnitClip::Swim) pose={7,motion.phase};
        else if (motion.clip==UnitClip::SwimIdle) pose={7,0};
        static constexpr auto golemSheet=levelSheet(brummfels,1000);
        golemArt.draw(renderer,golemSheet,pose,foot,pixelSize/2,
                      motion.heading.x<0 ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE,tint,motion.level);
        return;
    }
    if (StrategyCampaign::extraFighter(entity.kind)) {
        drawExtraFighter(renderer,entity,foot,pixelSize/2,tint,motion);
        return;
    }
    const int column = unitColumn(entity.kind, entity.enemy);
    if (column >= 0) {
        auto direction = SpriteSequence::facing(motion.heading);
        const bool corrupted = entity.kind == StrategyCampaign::DarkMarshal;
        const float size = corrupted ? 1.45f : 1.0f;
        const Uint8 cracksAlpha = corrupted ? corruptionAlpha() : 0;
        if (motion.clip == UnitClip::Swim || motion.clip == UnitClip::SwimIdle) {
            auto* swimTexture=swimSheets.get(renderer,motion.level);
            if (!swimTexture) return;
            const int frame = motion.clip == UnitClip::Swim ? SpriteSequence::walkingFrame(motion.phase) : 0;
            SDL_SetTextureColorMod(swimTexture, tint.r, tint.g, tint.b);
            SwimSprites::draw(renderer, swimTexture, column + 1, frame, direction, foot, pixelSize/2);
            if (marshalSwimCracks && cracksAlpha) {
                SDL_SetTextureAlphaMod(marshalSwimCracks, cracksAlpha);
                SDL_SetTextureColorMod(marshalSwimCracks, tint.r, tint.g, tint.b);
                SwimSprites::draw(renderer, marshalSwimCracks, SwimSprites::marshalCracks, frame, direction, foot, pixelSize/2);
            }
            return;
        }
        const float gestureScale=pixelSize*SpriteSequence::unitSpriteScale*size;
        const auto drawCracks = [&](int frame, SDL_FPoint anchor) {
            if (marshalCracks && cracksAlpha) {
                SDL_SetTextureAlphaMod(marshalCracks,cracksAlpha);
                SDL_SetTextureColorMod(marshalCracks,tint.r,tint.g,tint.b);
                SpriteSequence::draw(renderer,marshalCracks,SpriteSequence::marshalCracks(frame,direction.row),anchor,pixelSize/2,direction.flip);
            }
        };
        if (motion.clip==UnitClip::Idle) {
            const double elapsed=motion.idleSeconds>=0 ? motion.idleSeconds : idleClock+column*0.37f+entity.id*0.11f;
            const auto pose=gestures.idlePose(column+1,direction,elapsed);
            if (gestures.drawIdle(renderer,column+1,direction,foot,pixelSize/2,pose,tint,motion.level)) {
                if (corrupted) drawCracks(0,FigureAnimations::headAnchor(RosterSprites::marshal.clips[pose.index],
                                                                         pose.phase,foot,gestureScale,direction.flip));
                return;
            }
        }
        if (motion.clip==UnitClip::Attack) {
            const int variant=std::clamp(motion.attackVariant,0,corrupted?4:2);
            const float phase=campPhase(motion.phase,column,variant);
            if (gestures.drawAttack(renderer,column+1,variant,direction,foot,pixelSize/2,phase,tint,motion.level)) {
                if (entity.kind==StrategyCampaign::Archer)
                    drawArrows(renderer,motion,foot,gestureScale,variant);
                if (corrupted) {
                    const auto& clip=variant<3 ? RosterSprites::marshal.clips[direction.row*8+5+variant]
                                               : RosterSprites::eclipse.clips[direction.row*2+variant-3];
                    drawCracks(0,FigureAnimations::headAnchor(clip,phase,foot,gestureScale,direction.flip));
                }
                if (corrupted && variant>=3) {
                    static constexpr SDL_FPoint hands[5]{{0,-6},{-17,-7},{-20,-13},{-21,-11},{0,-32}};
                    static constexpr SDL_FPoint rain[5]{{0,30},{-61,0},{-64,-18},{-61,-33},{0,-70}};
                    const auto point=variant==3 ? hands[direction.row] : rain[direction.row];
                    const SDL_FPoint anchor{foot.x+(direction.flip==SDL_FLIP_HORIZONTAL?-point.x:point.x)*gestureScale,
                                            foot.y+point.y*gestureScale};
                    drawShot(renderer,{RosterSprites::marshalShots+variant-3,phase},anchor,{},
                             {variant==3?-68.0f:0.0f,0},gestureScale,motion,true);
                }
                drawImpact(renderer,motion,pixelSize/2,impact);
                return;
            }
        }
        auto* unitTexture=unitSheets.get(renderer,motion.level);
        if (!unitTexture) return;
        int frame = 0;
        if (motion.clip == UnitClip::Walk) frame = SpriteSequence::walkingFrame(motion.phase);
        if (motion.clip == UnitClip::Attack || motion.clip == UnitClip::Spin)
            frame = SpriteSequence::attackFrame(motion.phase);
        if (motion.clip == UnitClip::Spin && column >= 1 && column <= 3)
            direction = {SpriteSequence::directions, SDL_FLIP_NONE};
        SDL_SetTextureColorMod(unitTexture, tint.r, tint.g, tint.b);
        SpriteSequence::draw(renderer,unitTexture,SpriteSequence::camp(column,frame,direction.row),
                             foot,pixelSize/2,direction.flip);
        drawCracks(frame,foot);
        return;
    }
    SDL_FRect source{};
    auto* texture = buildingArt(entity.kind,entity.enemy,motion.level,source);
    if (!texture) return;
    const auto box = spriteBounds(entity.kind, entity.enemy, foot, pixelSize);
    const float x = std::round(box.x), y = std::round(box.y);
    const SDL_FRect pixels{x, y, std::round(box.x + box.w) - x, std::round(box.y + box.h) - y};
    if (pixels.w <= 0 || pixels.h <= 0) return;
    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    if (tint.a!=255) SDL_SetTextureAlphaMod(texture,tint.a);
    SDL_RenderTexture(renderer, texture, &source, &pixels);
    if (tint.a!=255) SDL_SetTextureAlphaMod(texture,255);
}

void Atlas::drawExtraFighter(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot,
                              float scale, SDL_Color tint, const UnitMotion& motion) const {
    const auto kind=entity.kind;
    const double elapsed=idleClock+entity.id*0.17f;
    const bool attacking=motion.clip==UnitClip::Attack || motion.clip==UnitClip::Spin;
    const float phase=attacking?std::clamp(motion.phase,0.0f,1.0f):-1.0f;
    const bool left=motion.heading.x<0;
    const auto flip=left?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE;
    if (kind==StrategyCampaign::Bee || kind==StrategyCampaign::Dragonfly) {
        const bool bee=kind==StrategyCampaign::Bee;
        static constexpr auto beeSheet=RosterSprites::levelSheet(RosterSprites::bee,1000);
        static constexpr auto flySheet=RosterSprites::levelSheet(RosterSprites::dragonfly,1000);
        const auto& sheet=bee ? beeSheet : flySheet;
        const auto& texture=(bee ? beeGestures : dragonflyGestures)[std::clamp(motion.level,1,3)-1];
        SDL_FPoint center{foot.x,foot.y-(bee?30:33)*scale};
        if (!attacking) {
            // Moving uses the same wing cycle as hovering, without the four stationary gestures.
            const bool idle=motion.clip==UnitClip::Idle;
            const auto clips=std::span(sheet.clips).first(idle?5:1);
            const double time=idle && motion.idleSeconds>=0 ? motion.idleSeconds : elapsed;
            const auto pose=RosterSprites::idle(clips,time,RosterSprites::IdleBase::LoopFirst);
            texture.draw(renderer,sheet,pose,center,scale,flip,tint,motion.level);
            return;
        }

        static constexpr int contacts[][3]{{19,24,33},{22,31,27}};
        const int variant=attackArtwork(motion);
        const auto& clip=sheet.clips[5+variant];
        const RosterSprites::Pose pose{5+variant,hitPhase(phase,clip,contacts[bee?0:1][variant])};
        const int frame=clip.frame(pose.phase);
        if (variant==0 && bee && motion.attackTarget) {
            // Hold the authored flash (140,92) on target for frames 19 through 23.
            const float u=std::clamp(std::min(phase-0.18f,0.95f-phase)/0.31f,0.0f,1.0f);
            const float weight=u*u*(3-2*u);
            center.x=std::lerp(center.x,motion.attackTarget->x+(left?93:-92)*scale,weight);
            center.y=std::lerp(center.y,motion.attackTarget->y-31*scale,weight);
        } else if (variant==0 && !bee) {
            static_assert(std::size(RosterSprites::laserPath)==RosterSprites::dragonfly.clips[5].ends.size());
            const auto [x,y]=RosterSprites::laserPath[frame];
            center.x+=(left?-x:x)*scale;
            center.y+=y*scale;
        }
        texture.draw(renderer,sheet,pose,center,scale,flip,tint,motion.level);
        if (variant>0) {
            const int shot=(bee?RosterSprites::beeShots:RosterSprites::dragonflyShots)+variant-1;
            const SDL_FPoint origin=bee ? (variant==1 ? SDL_FPoint{18,-33} : SDL_FPoint{16,0}) : SDL_FPoint{20,0};
            const SDL_FPoint contact=bee ? (variant==1 ? SDL_FPoint{48,35} : SDL_FPoint{84,17})
                                         : (variant==1 ? SDL_FPoint{124,9} : SDL_FPoint{136,0});
            drawShot(renderer,{shot,pose.phase},center,origin,contact,scale,motion);
        } else if (!bee && motion.attackTarget) {
            // The compact lenses are six pixels apart. Each beam launches and retracts separately.
            for (int eye=0;eye<2;++eye) {
                const int age=frame-18-2*eye;
                if (age<0 || age>18) continue;
                const int x=eye==0 ? 16 : 13;
                const int y=(eye==0 ? -3 : 3)+(frame>=30 ? 1 : frame>=22 && frame<=24 ? -1 : 0);
                const SDL_FPoint lens{center.x+(left?-x-1:x)*scale,center.y+y*scale};
                const SDL_FPoint target{motion.attackTarget->x,motion.attackTarget->y+(eye==0?-3:3)*scale};
                const float start=age==18 ? 0.65f : 0.0f, end=age==0 ? 0.68f : 1.0f;
                const SDL_FPoint from{std::lerp(lens.x,target.x,start),std::lerp(lens.y,target.y,start)};
                const SDL_FPoint to{std::lerp(lens.x,target.x,end),std::lerp(lens.y,target.y,end)};
                SDL_SetRenderDrawColor(renderer,116,16,35,255);
                FigureAnimations::pixelLine(renderer,from,to,5,scale);
                SDL_SetRenderDrawColor(renderer,255,54,35,255);
                FigureAnimations::pixelLine(renderer,from,to,3,scale);
                SDL_SetRenderDrawColor(renderer,255,242,196,255);
                FigureAnimations::pixelLine(renderer,from,to,1,scale);
            }
        }
        drawImpact(renderer,motion,scale,impact);
        return;
    }
    if (kind!=StrategyCampaign::Scout || !scout) return;
    const int direction=SpriteSequence::facing(motion.heading).row;
    const bool rear=direction>=3;
    if (attacking && scoutAttack) {
        const int frame=(rear?6:0)+std::min(5,static_cast<int>(phase*6));
        FigureAnimations::drawCell(renderer,scoutAttack,frame,6,48,40,{24,34},foot,scale*2,flip,tint);
        return;
    }
    const bool swimming=motion.clip==UnitClip::Swim || motion.clip==UnitClip::SwimIdle;
    if (swimming) {
        const int frame=motion.clip==UnitClip::Swim?static_cast<int>(motion.phase*8)%8:0;
        FigureAnimations::drawCell(renderer,scout,16+frame,4,32,32,{16,28},foot,scale*2,flip,tint);
    } else if (motion.clip==UnitClip::Walk) {
        const int frame=(rear?36:4)+static_cast<int>(motion.phase*8)%8;
        FigureAnimations::drawCell(renderer,scout,frame,4,32,32,{16,30},foot,scale*2,flip,tint);
    } else if (direction==2 && scoutSide) {
        FigureAnimations::drawCell(renderer,scoutSide,static_cast<int>(elapsed*5)%4,4,32,32,{16,30},
                                   foot,scale*2,flip,tint);
    } else {
        const int frame=(rear?32:0)+static_cast<int>(elapsed*5)%4;
        FigureAnimations::drawCell(renderer,scout,frame,4,32,32,{16,30},foot,scale*2,flip,tint);
    }
}

int Atlas::unitColumn(StrategyCampaign::Kind kind, bool enemy) const {
    using Campaign = StrategyCampaign;
    if (kind < Campaign::Worker) return -1;
    if (!enemy) return kind <= Campaign::Spark ? kind - Campaign::Worker : -1;
    if (kind == Campaign::Worker) return 6;
    if (kind == Campaign::DarkMarshal) return 7;
    return kind >= Campaign::Guard ? kind - Campaign::Worker : -1;
}

} // namespace StrategySprites
