#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "game/model/world_model.h"
#include "game/view/tile_renderer.h"
#include "game/view/world_renderer.h"

uint32_t g_tilesRendered = 0;

static void check(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static std::vector<uint32_t> copyFrame(const SDL_Surface* surface) {
    std::vector<uint32_t> result(surface->w * surface->h);
    for (int y = 0; y < surface->h; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(
            static_cast<const unsigned char*>(surface->pixels) + y * surface->pitch);
        std::copy_n(row, surface->w, result.data() + y * surface->w);
    }
    return result;
}

static void checkOuterOcean(WorldRenderer& view, SDL_Renderer* renderer, SDL_Surface* surface) {
    const auto empty = SDL_MapSurfaceRGBA(surface, 255, 0, 255, 255);
    const auto snapshot = [&](float zoom, float x, float y) {
        SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, x, y);
        SDL_RenderPresent(renderer);
        auto pixels = copyFrame(surface);
        check(std::find(pixels.begin(), pixels.end(), empty) == pixels.end(),
              "The ocean covers the entire output without gaps between tiles");
        return pixels;
    };

    // The map occupies the middle half of the viewport, with sea on all sides.
    const auto before = snapshot(0.25f, 240, 135);
    check(snapshot(0.25f, 240, 135) == before, "Ocean animation waits for the simulation clock");
    view.update(0.7);
    const auto after = snapshot(0.25f, 240, 135);
    std::array<int, 4> changes{};
    for (int y = 0; y < surface->h; ++y) for (int x = 0; x < surface->w; ++x) {
        const int i = y * surface->w + x;
        if (before[i] == after[i]) continue;
        changes[0] += x < 128;
        changes[1] += x >= surface->w - 128;
        changes[2] += y < 72;
        changes[3] += y >= surface->h - 72;
    }
    for (int count : changes) check(count > 1000, "Waves animate beyond every map edge");

    // Outside the map, a camera pan must move complete world-aligned pixel blocks.
    const auto sea = snapshot(1, 1500, 1000);
    constexpr int pan = 7;
    const auto shifted = snapshot(1, 1500 + pan, 1000);
    for (int y = 0; y < surface->h; ++y) {
        const int row = y * surface->w;
        check(std::equal(sea.begin() + row, sea.begin() + row + surface->w - pan, shifted.begin() + row + pan),
              "Panning moves the open sea with the world");
        for (int x = 0; x < surface->w; ++x)
            check(sea[row+x] == sea[(y / PIXEL_SIZE * PIXEL_SIZE) * surface->w + x / PIXEL_SIZE * PIXEL_SIZE],
                  "Offshore waves use the same pixel size as the map");
    }
    for (float zoom : {0.1f, 0.173f, 0.45f, 0.87f, 1.3f, 12.5f}) {
        snapshot(zoom, -2484.75f * zoom, -1941.4f * zoom);
        snapshot(zoom, 1831.6f, 1237.9f);
    }
}

static void checkPlayableWater(SDL_Renderer* renderer, SDL_Surface* surface) {
    // Use real river terrain for one view and a controlled deep-water coast
    // for the other, keeping both fixtures inside the playable map.
    for (const bool deepCoast : {false, true}) {
        const auto coast = +[](int x, int) {
            if (x < 29) return Biome::DEEP_WATER;
            if (x < 32) return Biome::SHALLOW_WATER;
            return Biome::SAND;
        };
        TileModel world(Selection{}, deepCoast ? coast : nullptr);
        TileRenderer view(renderer, world);
        const Point tile = deepCoast ? Point{28, 28} : Point{42, 20};
        constexpr float zoom = 1.5f;
        const auto center = TileModel::tileToWorld(tile.x, tile.y);
        const float ox = surface->w * 0.5f - center.x * zoom;
        const float oy = surface->h * 0.5f - center.y * zoom;
        auto snapshot = [&] {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            view.render(zoom, ox, oy, surface->w, surface->h);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const auto before = snapshot();
        view.update(0.8);
        const auto after = snapshot();
        const auto target = world.getBiome(tile.x, tile.y);
        check(TileModel::isWaterBiome(target), "Playable water fixtures cover shallow and deep water");
        int changes = 0;
        for (int y = 0; y + 2 < surface->h; y += 3) {
            for (int x = 0; x + 2 < surface->w; x += 3) {
                const int index = y * surface->w + x;
                if (before[index] == after[index]) continue;
                check(after[index] == after[index + 2] && after[index] == after[index + 2 * surface->w],
                      "Playable water scales as square pixel blocks");
                const auto position = TileModel::worldToTile((x + 0.5f - ox) / zoom, (y + 0.5f - oy) / zoom);
                const auto tx = static_cast<int>(std::round(position.x));
                const auto ty = static_cast<int>(std::round(position.y));
                if (std::abs(tx - position.x) > 0.42f || std::abs(ty - position.y) > 0.42f) continue;
                const auto biome = world.getBiome(tx, ty);
                check(TileModel::isWaterBiome(biome), "Playable water animation stays off dry terrain");
                changes += biome == target;
            }
        }
        check(changes > 100, "Playable shallow and deep water have animated surface coverage");
    }
}

static void checkWaterGlints(SDL_Renderer* renderer, SDL_Surface* surface) {
    // Sample the material without the scrolling UVs. Any movement here comes
    // from the eight MCP frames, not from the current or a camera pan.
    using namespace WaterSurface;
    Lighting lighting;
    auto* texture=makeTexture(renderer,pattern(Style::Deep).data(),size,SDL_BLENDMODE_NONE);
    check(texture!=nullptr,"Create a water sample texture");
    const auto sample=[&](int tick) {
        lighting.set(Daylight{},tick,true);
        lighting.apply({texture,nullptr,nullptr},nullptr);
        SDL_RenderClear(renderer);
        SDL_FRect rect{0,0,float(size),float(size)};
        SDL_RenderTexture(renderer,texture,nullptr,&rect);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto first=sample(0);
    check(sample(1)==first && sample(2)!=first,"Reflections animate once per two water ticks");
    check(sample(16)==first,"The 1.6 second reflection loop closes");
    SDL_DestroyTexture(texture);
}

static void checkWaterLighting(SDL_Renderer* renderer, SDL_Surface* surface) {
    // Check the material before the final scene-wide color pass. A full-screen
    // tint alone must not make these tests pass.
    const auto coast=+[](int x,int) {
        return x<125 ? Biome::DEEP_WATER : x<131 ? Biome::SHALLOW_WATER : Biome::SAND;
    };
    for (const auto tile : {Point{121,128}, Point{128,128}, Point{42,20}}) {
        const bool river=tile.x==42;
        TileModel world(Selection{},river ? nullptr : coast);
        check(!river || world.isRiverTile(tile.x,tile.y),"The river lighting fixture is in the current");
        TileRenderer view(renderer,world);
        view.setQuality(GameSettings::Economy);
        const auto center=TileModel::tileToWorld(tile.x,tile.y);
        const auto draw=[&](double hour) {
            DayCycle clock;
            clock.advance((hour+12)*DayCycle::period/24);
            view.light.sky=clock.light();
            g_tilesRendered=0;
            SDL_RenderClear(renderer);
            view.render(1.f,surface->w/2-center.x,surface->h/2-center.y,surface->w,surface->h);
            SDL_RenderPresent(renderer);
            SDL_FColor mean{};
            for (int y=-5;y<=5;++y) for (int x=-10;x<=10;++x) {
                SDL_Color c;
                check(SDL_ReadSurfacePixel(surface,surface->w/2+x,surface->h/2+y,&c.r,&c.g,&c.b,&c.a),
                      "Read a water sample");
                mean.r+=c.r; mean.g+=c.g; mean.b+=c.b;
            }
            return mean;
        };
        const auto noon=draw(12);
        const auto daytime=copyFrame(surface);
        view.update(1);
        draw(12);
        check(!g_tilesRendered && copyFrame(surface)==daytime,"Economy holds still at a fixed hour");
        const auto night=draw(0);
        check(g_tilesRendered && night.g<noon.g*.82f && night.b>night.g,
              "The moon cools and darkens cached water even with waves disabled");
        const auto dawn=draw(6.5), dusk=draw(17.5);
        check(dawn.r>noon.r && dusk.r>dawn.r && dusk.b<dawn.b,
              "Dawn and sunset have distinct reflections on deep water, shallows and rivers");
        draw(12);
        check(copyFrame(surface)==daytime,"A full light cycle restores the same surface and foam");
    }
}

static void checkRiverTextureDirection(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel world(Selection{});
    // Sample both sides of a bend, where the horizontal current changes direction.
    const std::array<Point, 2> tiles{{{42, 17}, {45, 21}}};
    for (const auto tile : tiles) {
        TileRenderer view(renderer, world);
        constexpr float zoom = 1.5f;
        const auto center = TileModel::tileToWorld(tile.x, tile.y);
        const int cx = surface->w / 2, cy = surface->h / 2;
        auto snapshot = [&] {
            SDL_RenderClear(renderer);
            view.render(zoom, cx - center.x * zoom, cy - center.y * zoom, surface->w, surface->h);
            SDL_RenderPresent(renderer);
            return copyFrame(surface);
        };
        const auto before = snapshot();
        constexpr float elapsed = 0.4f;
        view.update(elapsed);
        const auto after = snapshot();
        const auto flow = world.getCurrentAtWorld(center.x, center.y);
        const int dx = static_cast<int>(std::round(flow.x * elapsed / WaterSurface::worldPixelSize)) * 3;
        const int dy = static_cast<int>(std::round(flow.y * elapsed / WaterSurface::worldPixelSize)) * 3;
        check(dx != 0 || dy != 0, "Direction fixtures have a visible river current");
        const auto distance = [](uint32_t a, uint32_t b) {
            int result = 0;
            for (int shift = 0; shift < 32; shift += 8)
                result += std::abs(static_cast<int>((a >> shift) & 255u) - static_cast<int>((b >> shift) & 255u));
            return result;
        };
        int downstreamError = 0, upstreamError = 0;
        for (int y = cy - 9; y <= cy + 9; y += 3) {
            for (int x = cx - 12; x <= cx + 12; x += 3) {
                const auto color = before[y * surface->w + x];
                downstreamError += distance(color, after[(y + dy) * surface->w + x + dx]);
                upstreamError += distance(color, after[(y - dy) * surface->w + x - dx]);
            }
        }
        check(downstreamError < upstreamError, "The rendered texture follows the local river current");
    }
}

static void checkCameraCache(SDL_Renderer* renderer, SDL_Surface* surface, float zoom) {
    TileModel world(Selection{});
    TileRenderer view(renderer, world);
    const auto center = TileModel::tileToWorld(128, 128);
    const float ox = surface->w * 0.5f - center.x * zoom;
    const float oy = surface->h * 0.5f - center.y * zoom;
    auto snapshot = [&](int pan) {
        g_tilesRendered = 0;
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, ox + pan, oy, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto before = snapshot(0);
    const auto fullTiles = g_tilesRendered;
    check(g_tilesRendered > 0, "The view renders terrain on the first frame");
    constexpr int pan = 5;
    const auto after = snapshot(pan);
    check(g_tilesRendered == 0, "A small pan reuses the terrain texture");
    for (int y = 0; y < surface->h; ++y) {
        const auto row = y * surface->w;
        check(std::equal(before.begin() + row, before.begin() + row + surface->w - pan,
                         after.begin() + row + pan), "Cached terrain follows the camera pan");
    }
    view.update(0.1);
    const auto animated = snapshot(pan);
    check(g_tilesRendered > 0 && animated != after, "The cache refreshes animated water");
    check(g_tilesRendered < fullTiles, "Water refreshes without submitting static land");
    const auto updated = snapshot(0);
    TileRenderer fresh(renderer, world);
    fresh.update(0.1);
    SDL_RenderClear(renderer);
    fresh.render(zoom, ox, oy, surface->w, surface->h);
    SDL_RenderPresent(renderer);
    check(copyFrame(surface) == updated, "In-place water refresh matches a full redraw");
}

static void checkTileTransitions(SDL_Renderer* renderer, SDL_Surface* surface) {
    const int cx = surface->w / 2, cy = surface->h / 2;
    const auto empty = SDL_MapSurfaceRGBA(surface, 255, 0, 255, 255);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    const auto render = [&](TileRenderer& view, SDL_FPoint focus, float zoom) {
        SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255);
        SDL_RenderClear(renderer);
        view.render(zoom, cx - focus.x * zoom, cy - focus.y * zoom, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        SDL_BlendMode blend;
        check(SDL_GetRenderDrawBlendMode(renderer, &blend) && blend == SDL_BLENDMODE_ADD,
              "Ground rendering restores the previous blend mode");
        const auto pixels = copyFrame(surface);
        check(std::find(pixels.begin(), pixels.end(), empty) == pixels.end() &&
              std::find(pixels.begin(), pixels.end(), 0u) == pixels.end(),
              "Rounded shoreline, ledges and interior tile corners leave no holes");
    };
    const auto sample = [&](int x, int y) {
        SDL_Color color{};
        check(SDL_ReadSurfacePixel(surface, x, y, &color.r, &color.g, &color.b, &color.a), "Read terrain sample");
        return color;
    };

    // An east-west shore used to zigzag by eight native pixels every tile.
    TileModel coast({}, +[](int x, int y) { return x+y <= 128 ? Biome::GRASS : Biome::SHALLOW_WATER; });
    TileRenderer banks(renderer, coast);
    banks.reserveGround({-2000,0,4000,4000});
    const auto center = TileModel::tileToWorld(64.25f,64.25f);
    render(banks, center, 0.5f);
    int low = cy+20, high = cy-20;
    for (int x = 0; x < surface->w; ++x) {
        int y = cy-12;
        for (; y < cy+12; ++y) {
            const auto c = sample(x,y);
            if (c.b > c.g) break;
        }
        low = std::min(low,y);
        high = std::max(high,y);
    }
    check(low >= cy-2 && high <= cy+5 && high-low <= 3, "The bank follows the channel without diamond teeth");
    check(!coast.isWaterAt(TileModel::tileToWorld(64,64)) && coast.isWaterAt(TileModel::tileToWorld(64,65)),
          "The visual transition preserves the playable shoreline");

    // The same land material must reveal relative height, even without trees
    // and cliff textures in the distant view.
    TileModel meadow({}, +[](int, int) { return Biome::GRASS; });
    float valleyLight = 0, summitLight = 0;
    bool front = false, side = false;
    for (int y = 16; y < 112; ++y) {
        for (int x = 16; x < 112; ++x) {
            const auto v = TerrainArt::groundVertex(meadow, TILE_SIZE, {x,y});
            front |= v.rock > 0.75f && v.side < 0.1f;
            side |= v.rock > 0.75f && v.side > 0.9f;
            if (v.rock > 0 || std::abs(v.light - 1) > 0.01f) continue;
            const float light = 0.3f*v.color.r + 0.6f*v.color.g + 0.1f*v.color.b;
            if (v.height == TileModel::lowland) valleyLight = light;
            if (v.height == TileModel::maxElevation) summitLight = light;
        }
    }
    check(valleyLight > 0 && summitLight > valleyLight + 0.2f, "High grass reads brighter than low grass at equal illumination");
    check(front && side, "The terrain exposes both front and side faces");

    // At this bend the side projection used to stretch a single ledge across
    // as many as 42 world pixels. Measure the warm rock against the green bank.
    TileModel bend(Selection{true,732,480,{8,18,44,255}});
    TileRenderer cliffs(renderer, bend);
    const auto face = TerrainArt::groundVertex(bend,TILE_SIZE,{588,571});
    check(face.side > .9f && face.rock > .75f, "The fixture samples an exposed side wall");
    auto corner = TileModel::tileToWorld(587.5f,570.5f);
    corner.y -= face.height;
    for (const int zoom : {1,2}) {
        render(cliffs, corner, static_cast<float>(zoom));
        int widest = 0;
        for (int dy = -14; dy <= 14; ++dy) {
            int width = 0;
            for (int dx = -48; dx <= 48; ++dx) {
                const auto c = sample(cx + dx*zoom, cy + dy*zoom);
                width += c.r > c.g - 5 && c.r > c.b + 8;
            }
            widest = std::max(widest, width);
        }
        check(widest >= 10 && widest <= 26, "Side ledge remains visible without horizontal streaks");
    }

    // Keep water, trees and ambient colour fixed. The same side wall must
    // catch the low sun from only one direction without rebuilding terrain.
    DayCycle clock;
    clock.advance(DayCycle::period*5/24);
    cliffs.light.sky=clock.light();
    render(cliffs,corner,2);
    const auto dusk=sample(cx,cy);
    clock.advance(DayCycle::period*14/24);
    cliffs.light.sky=clock.light();
    g_tilesRendered=0;
    render(cliffs,corner,2);
    const auto dawn=sample(cx,cy);
    check((int(dawn.r)-dusk.r)*face.eastSlope>3 && g_tilesRendered==0,
          "Sunlight changes sides on cached cliffs");

    // A high-contrast material change lies exactly on a chunk boundary.
    TileModel split({}, +[](int x, int) { return x < 64 ? Biome::GRASS : Biome::SNOW; });
    TileRenderer field(renderer, split);
    split.reserveTrees({0,2000},2000,2000);
    field.reserveGround({-2000,0,4000,4000});
    // Keep the original sloped crossing in the no-gaps check. Measure colour
    // interpolation on a level stretch so relief cannot shadow just one sample.
    auto seam = TileModel::tileToWorld(63.5f,55.5f);
    seam.y -= split.getElevationAtVertex(64,56);
    render(field, seam, 0.5f);
    check(TerrainArt::groundVertex(split, TILE_SIZE, {64,56}).rock == 0,
          "The snow line blends the ground across the sloped chunk seam");
    int row = 24;
    for (; row < 144; ++row) {
        const float h = split.getElevationAtVertex(64,row);
        bool flat = true;
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                flat &= split.getElevationAtVertex(64+dx,row+dy) == h;
        if (flat) break;
    }
    check(row < 144, "The chunk seam includes a flat plateau");
    seam = TileModel::tileToWorld(63.5f,row - 0.5f);
    seam.y -= split.getElevationAtVertex(64,row);
    render(field, seam, 0.5f);
    const auto left = sample(cx-24,cy), middle = sample(cx,cy), right = sample(cx+24,cy);
    check(left.b+25 < middle.b && middle.b+25 < right.b, "Snow and grass share an intermediate tone at the seam");
    for (int x = cx-8; x < cx+8; ++x)
        check(std::abs(sample(x,cy).b - sample(x+1,cy).b) < 30, "No abrupt colour step along the terrain seam");

    TileModel terrain({});
    TileRenderer scene(renderer, terrain);
    for (float zoom : {0.1f, 0.14f, 0.237f, 0.33f, 0.43f, 0.67f, 1.35f, 3.0f, 12.5f})
        render(scene, TileModel::tileToWorld(135,166), zoom);
}

static void checkDistantPatches(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel world(Selection{});
    TileRenderer view(renderer, world);
    const auto center = TileModel::tileToWorld(512, 512);
    const auto draw = [&](TileRenderer& camera, float zoom, int pan) {
        g_tilesRendered = 0;
        SDL_RenderClear(renderer);
        camera.render(zoom, surface->w/2 - center.x*zoom + pan, surface->h/2 - center.y*zoom,
                      surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    const auto first = draw(view, 0.1f, 0);
    const auto full = g_tilesRendered;
    draw(view, 0.12f, 0);
    check(g_tilesRendered == 0, "A zoom into already visible distant terrain reuses its patches");
    const auto moved = draw(view, 0.1f, 180);
    check(g_tilesRendered > 0 && g_tilesRendered < full/2, "A long pan builds only the newly exposed strip");
    for (int y = 0; y < surface->h; ++y) {
        const auto row = y*surface->w;
        check(std::equal(first.begin()+row, first.begin()+row+surface->w-180, moved.begin()+row+180),
              "Distant patches meet without a shift during a long pan");
    }
    draw(view, 0.4f, 0);
    view.update(0.7);
    const auto returned = draw(view, 0.1f, 0);
    check(g_tilesRendered > 0 && g_tilesRendered < full && returned != first,
          "Returning to the overview refreshes water without regenerating the ground");
    TileRenderer fresh(renderer, world);
    fresh.update(0.7);
    check(returned == draw(fresh, 0.1f, 0), "Revisited patches match a fresh animated overview");
}

static void checkBuildingClearing(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel forest(Selection{}, +[](int, int) { return Biome::FOREST; });
    const auto center = TileModel::tileToWorld(128, 128);
    const auto draw = [&](TileRenderer& view) {
        g_tilesRendered = 0;
        SDL_RenderClear(renderer);
        view.render(0.5f, surface->w/2, surface->h/2 - center.y*0.5f, surface->w, surface->h);
        SDL_RenderPresent(renderer);
        return copyFrame(surface);
    };
    TileRenderer view(renderer, forest);
    const auto before = draw(view);
    const auto full = g_tilesRendered;
    DayCycle clock;
    clock.advance(DayCycle::period*5/24);
    view.light.sky=clock.light();
    check(before!=draw(view) && g_tilesRendered==0,"Forest shadows turn without rebuilding the ground");
    view.light.sky={};
    view.reserveGround({4096,4096,96,64});
    check(before == draw(view) && g_tilesRendered == 0, "A distant build leaves visible ground cached");
    const SDL_FRect clearing{-80,center.y-80,160,160};
    forest.reserveTrees(center,80,80);
    view.reserveGround(clearing);
    const auto after = draw(view);
    check(after != before && g_tilesRendered > 0 && g_tilesRendered < full,
          "The footprint clears nearby trees while preserving unrelated patches");
    TileRenderer fresh(renderer, forest);
    fresh.reserveGround(clearing);
    check(after == draw(fresh), "Building across a patch boundary removes the entire tree crown");
}

static void checkDryCameraCache(SDL_Renderer* renderer, SDL_Surface* surface) {
    TileModel world(Selection{}, +[](int, int) { return Biome::GRASS; });
    TileRenderer view(renderer, world);
    const auto center = TileModel::tileToWorld(128, 128);
    const float ox = surface->w * 0.5f - center.x, oy = surface->h * 0.5f - center.y;
    view.render(1.0f, ox, oy, surface->w, surface->h);
    g_tilesRendered = 0;
    view.update(1.0);
    view.render(1.0f, ox, oy, surface->w, surface->h);
    check(g_tilesRendered == 0, "Water ticks leave cached dry terrain intact");
    view.render(1.0f, ox + 96.0f, oy, surface->w, surface->h);
    check(g_tilesRendered > 0, "Panning beyond the cached margin renders the new terrain");
}

static void checkSeeds() {
    WorldModel first(0),repeat(0),other(4294967295u);
    check(first.getPixels()==repeat.getPixels(),"The same seed recreates the entire world map");
    check(first.getPixels()!=other.getPixels(),"A new seed changes the world map");
    // Match cells of the same colour to guard against using only the biome as a seed.
    for (int y=0;y<MAP_HEIGHT;y+=PIXEL_SIZE) for (int x=0;x<MAP_WIDTH;x+=PIXEL_SIZE) {
        const auto site=first.selectionAt(x,y);
        if (site.regionId()!=other.selectionAt(x,y).regionId()) continue;
        TileModel a(site),b(repeat.selectionAt(x,y)),c(other.selectionAt(x,y));
        auto recoloured=site;
        recoloured.selectionColor.r^=1;
        check(a.terrainSeed()==TileModel(recoloured).terrainSeed(),"Map colours do not seed new villages");
        check(a.terrainSeed()==b.terrainSeed() && a.terrainSeed()!=c.terrainSeed(),
              "Even identical cells in two maps use their own world seed");
        check(a.terrainSeed()!=TileModel(first.selectionAt(x+PIXEL_SIZE,y)).terrainSeed(),
              "Adjacent regions have different seeds");
        bool changed=false;
        for (int j=20;j<350;j+=19) for (int i=5;i<320;i+=17) {
            check(a.getBiome(i,j)==b.getBiome(i,j) && a.getElevationAtVertex(i,j)==b.getElevationAtVertex(i,j),
                  "The same world seed recreates the isometric terrain");
            const auto one=a.tree(j*TILE_SIZE+i),two=b.tree(j*TILE_SIZE+i);
            check(bool(one)==bool(two) && (!one || (one->art==two->art && one->foot.x==two->foot.x &&
                  one->foot.y==two->foot.y)),"Forest placement also repeats");
            changed|=a.getElevationAtVertex(i,j)!=c.getElevationAtVertex(i,j);
        }
        check(changed,"A different seed changes the isometric terrain");
        return;
    }
    check(false,"Expected matching biomes");
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    check(SDL_Init(SDL_INIT_VIDEO), "Initialize headless world-water renderer");
    checkSeeds();
    WorldModel world;
    const auto legacy=world.selectionAt(100,300);
    check(TileModel(legacy).terrainSeed()==legacy.regionId(),"Original story terrain is preserved");
    using Kind = WorldModel::WaterKind;
    int sea = 0, rivers = 0, lakes = 0;
    SDL_Point river{};
    for (int y = 2; y < MAP_HEIGHT; y += PIXEL_SIZE) for (int x = 2; x < MAP_WIDTH; x += PIXEL_SIZE) {
        const auto kind = world.getWaterKindAt(x, y);
        sea += kind == Kind::Sea; rivers += kind == Kind::River; lakes += kind == Kind::Lake;
        const auto flow = world.getRiverFlowAt(x, y);
        if (kind != Kind::River) {
            check(flow.x == 0 && flow.y == 0, "Ocean, lakes and dry land never acquire river currents");
            continue;
        }
        river = {x, y};
        check(std::abs(std::hypot(flow.x, flow.y) - 1.0f) < 0.0001f, "Every river cell has a normalized flow direction");
        const auto next = world.getWaterKindAt(x + std::round(flow.x) * PIXEL_SIZE, y + std::round(flow.y) * PIXEL_SIZE);
        check(next != Kind::None || x < PIXEL_SIZE || y < PIXEL_SIZE || x >= MAP_WIDTH - PIXEL_SIZE || y >= MAP_HEIGHT - PIXEL_SIZE,
              "Rivers join another river, a lake, the sea or the map boundary without dry gaps");
        if (rivers % 37 == 0) {
            int px = x, py = y, steps = 0;
            while (world.getWaterKindAt(px, py) == Kind::River && steps < MAP_WIDTH * MAP_HEIGHT / (PIXEL_SIZE * PIXEL_SIZE)) {
                const auto direction = world.getRiverFlowAt(px, py);
                px += static_cast<int>(std::round(direction.x)) * PIXEL_SIZE;
                py += static_cast<int>(std::round(direction.y)) * PIXEL_SIZE;
                ++steps;
            }
            check(steps < MAP_WIDTH * MAP_HEIGHT / (PIXEL_SIZE * PIXEL_SIZE), "River drainage never loops back on itself");
        }
    }
    check(sea > 100 && rivers > 100, "The main map contains distinct ocean and river networks");
    check(world.getPixels()[idx(river.x, river.y)] != WorldModel::packColor(SHALLOW_WATER.r, SHALLOW_WATER.g, SHALLOW_WATER.b, 255),
          "River channels have a distinct color from coastal sea water");
    check(world.getWaterKindAt(-0.1f, 0) == Kind::None && world.getWaterKindAt(MAP_WIDTH, 0) == Kind::None,
          "Water queries outside the map are dry and safe");
    const auto terrain = world.getPixels();
    auto* surface = SDL_CreateSurface(960, 540, SDL_PIXELFORMAT_RGBA32);
    auto* renderer = SDL_CreateSoftwareRenderer(surface);
    check(renderer != nullptr, "Create world-water preview renderer");
    {
        WorldRenderer view(renderer, world);
        auto snapshot = [&] {
            SDL_SetRenderDrawColor(renderer, 7, 11, 13, 17);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            view.render(0.5f, 0, 0);
            SDL_RenderPresent(renderer);
            Uint8 r, g, b, a; SDL_BlendMode blend;
            SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
            SDL_GetRenderDrawBlendMode(renderer, &blend);
            check(r == 7 && g == 11 && b == 13 && a == 17 && blend == SDL_BLENDMODE_ADD,
                  "Water effects restore drawing state for the UI");
            return copyFrame(surface);
        };
        const auto first = snapshot();
        view.update(0.75);
        const auto second = snapshot();
        int seaChanges = 0, riverChanges = 0, lakeChanges = 0;
        for (int y = 0; y < 540; ++y) for (int x = 0; x < 960; ++x) {
            if (first[y * 960 + x] == second[y * 960 + x]) continue;
            const auto kind = world.getWaterKindAt((x + 0.5f) * 2, (y + 0.5f) * 2);
            check(kind != Kind::None, "Animated water never paints over land");
            const int block = (y / 2) * 2 * 960 + (x / 2) * 2;
            check(first[y * 960 + x] == first[block] && second[y * 960 + x] == second[block],
                  "World water animation is aligned to scaled map pixels");
            seaChanges += kind == Kind::Sea;
            riverChanges += kind == Kind::River;
            lakeChanges += kind == Kind::Lake;
        }
        check(seaChanges > 10 && riverChanges > 5 && lakeChanges > 10,
              "Oceans, rivers and lakes animate after the base texture is clean");
        // The old sea overlay translated by three map cells right and one up
        // over these seven ticks. Its interior must no longer match that shift.
        int comparedSea = 0, differentSea = 0;
        const auto openSea = [&](int x, int y) {
            for (int dy : {-2, 0, 2}) for (int dx : {-2, 0, 2}) {
                if (world.getWaterKindAt((x + dx) * 2, (y + dy) * 2) != Kind::Sea) return false;
            }
            return true;
        };
        for (int y = 4; y < 536; y += 2) for (int x = 8; x < 952; x += 2) {
            if (!openSea(x, y) || !openSea(x - 6, y + 2)) continue;
            if (terrain[idx(x * 2, y * 2)] != terrain[idx((x - 6) * 2, (y + 2) * 2)]) continue;
            ++comparedSea;
            differentSea += second[y * 960 + x] != first[(y + 2) * 960 + x - 6];
        }
        check(comparedSea > 100 && differentSea > comparedSea / 4,
              "Open-sea patterns no longer scroll together across the map");

        // Compare the ticks on which each basin actually changes in the rendered map.
        std::vector<unsigned> lakeTicks;
        std::vector<SDL_Point> lakePixels;
        for (int y = 0; y < 540; y += 2) for (int x = 0; x < 960; x += 2) {
            const int id = world.getLakeIdAt(x * 2, y * 2);
            if (id < 0) continue;
            if (id >= static_cast<int>(lakeTicks.size())) lakeTicks.resize(id + 1);
            lakePixels.push_back({x, y});
        }
        // Bright shore foam may shimmer but must stay anchored to the same cells.
        const auto hasBrightFoam = [](const uint32_t& pixel) {
            return reinterpret_cast<const Uint8*>(&pixel)[0] > 125; // RGBA32 red channel
        };
        check(std::any_of(lakePixels.begin(), lakePixels.end(), [&](SDL_Point pixel) {
            return hasBrightFoam(second[pixel.y * 960 + pixel.x]);
        }), "Lake fixture includes bright shore foam");
        auto previous = second;
        for (int tick = 0; tick < 12; ++tick) {
            view.update(0.1);
            auto current = snapshot();
            for (const auto pixel : lakePixels) {
                const int index = pixel.y * 960 + pixel.x;
                check(hasBrightFoam(current[index]) == hasBrightFoam(second[index]),
                      "Lake shore foam shimmers in place without sliding around the bank");
                if (current[index] != previous[index])
                    lakeTicks[world.getLakeIdAt(pixel.x * 2, pixel.y * 2)] |= 1u << tick;
            }
            previous = std::move(current);
        }
        const auto active = std::find_if(lakeTicks.begin(), lakeTicks.end(), [](unsigned ticks) { return ticks != 0; });
        check(active != lakeTicks.end() && std::any_of(lakeTicks.begin(), lakeTicks.end(), [&](unsigned ticks) {
            return ticks != 0 && ticks != *active;
        }), "Separate lakes animate on different ticks");

        checkOuterOcean(view, renderer, surface);
        check(world.getPixels() == terrain && !world.isDirty(), "Water animation never changes terrain colors or selection seeds");
        world.selectTile(river.x, river.y);
        const auto selection = world.getSelection();
        check(WorldModel::packColor(selection.selectionColor.r, selection.selectionColor.g,
              selection.selectionColor.b, selection.selectionColor.a) == terrain[idx(selection.x, selection.y)],
              "GO INTO still uses the unanimated underlying map color");
        world.selectTile(-PIXEL_SIZE, 0);
        world.selectTile(MAP_WIDTH, MAP_HEIGHT);
        check(world.getSelection().x == selection.x && world.getSelection().y == selection.y,
              "The decorative ocean cannot replace the selected world");
    }
    checkPlayableWater(renderer, surface);
    checkWaterGlints(renderer, surface);
    checkWaterLighting(renderer, surface);
    checkRiverTextureDirection(renderer, surface);
    for (float zoom : {0.1f, 0.25f, 0.4f, 1.0f}) checkCameraCache(renderer, surface, zoom);
    checkDryCameraCache(renderer, surface);
    checkBuildingClearing(renderer, surface);
    checkDistantPatches(renderer, surface);
    checkTileTransitions(renderer, surface);
    SDL_DestroyRenderer(renderer); SDL_DestroySurface(surface); SDL_Quit();
    std::printf("Main-map water: %d sea, %d river, %d lake cells; routing and animation checks passed.\n", sea, rivers, lakes);
}
