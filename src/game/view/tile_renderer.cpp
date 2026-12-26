#include "tile_renderer.h"
#include "game/view/visible_texture.h"

TerrainArt::GroundVertex TerrainArt::groundVertex(TileModel& model, int extent, Point corner) {
    // All four diamonds share one set of material weights, even at chunk seams.
    const int x = corner.x, y = corner.y;
    const auto surface = model.terrainAtVertex(x, y);
    const float level = std::max(0.0f, (surface.height - TileModel::lowland) / TileModel::terraceRise);
    const int band = std::min(static_cast<int>(level), static_cast<int>(std::size(terraces[0])) - 2);
    const float blend = level - band;
    const int left = std::max(x - 1, 0), right = std::min(x, extent - 1);
    const int top = std::max(y - 1, 0), bottom = std::min(y, extent - 1);
    const Biome around[]{model.getBiome(left,top), model.getBiome(right,top),
                         model.getBiome(right,bottom), model.getBiome(left,bottom)};
    int land = 0, snow = 0, rockTiles = 0, trails = 0, deep = 0;
    SDL_FColor color{};
    for (const auto biome : around) {
        deep += biome == Biome::DEEP_WATER;
        if (TileModel::isWaterBiome(biome)) continue;
        const auto& ramp = terraces[static_cast<int>(biome) - static_cast<int>(Biome::SAND)];
        const auto a = ramp[band], b = ramp[band + 1];
        color.r += std::lerp(float(a.r), float(b.r), blend);
        color.g += std::lerp(float(a.g), float(b.g), blend);
        color.b += std::lerp(float(a.b), float(b.b), blend);
        ++land;
        snow += biome == Biome::SNOW;
        rockTiles += biome == Biome::ROCK;
        trails += biome != Biome::SAND && biome != Biome::ROCK;
    }

    auto position = TileModel::tileToWorld(x - 0.5f, y - 0.5f);
    const float depth = deep ? static_cast<float>(deep) / (4 - land) : 0.0f;
    if (!land) return {0, {}, 0, 0, position, position, depth};
    auto water = position;
    if (land < 4) {
        // Round both sides of each bend around a shallow, still margin. The
        // animated edge always stays on the wet side of the collision boundary.
        const auto wet = [](Biome b) { return TileModel::isWaterBiome(b); };
        const float dx = (TILE_WIDTH * 0.5f) * (wet(around[1]) - wet(around[3]));
        const float dy = (TILE_HEIGHT * 0.5f) * (wet(around[2]) - wet(around[0]));
        const float bend = (land - 2) * 0.43f;
        const float inset = land == 3 ? 0.75f : land == 2 ? 0.19f : 0.0f;
        position = {position.x + dx * bend, position.y + dy * bend};
        water = {water.x + dx * inset, water.y + dy * inset};
    }

    // Average each derivative across the slope to suppress one-tile ridges.
    const auto height = [&](int dx, int dy) { return model.getElevationAtVertex(x + dx, y + dy); };
    const float diagonal = height(1,1) - height(-1,-1);
    const float cross = height(1,-1) - height(-1,1);
    const float east = height(1,0), west = height(-1,0), south = height(0,1), north = height(0,-1);
    const float slopeX = (2 * (east - west) + diagonal + cross) * 0.032f;
    const float slopeY = (2 * (south - north) + diagonal - cross) * 0.032f;
    const float slope = slopeX * slopeX + slopeY * slopeY;
    const float diffuse = (TerrainArt::sunX * slopeX + TerrainArt::sunY * slopeY + TerrainArt::sunZ)
                        / std::sqrt(1.0f + slope);
    // Light rolls over convex lips and falls off at the foot of the same bank.
    const float curve = std::clamp((4 * surface.height - east - west - south - north) / TileModel::terraceRise, -1.0f, 1.0f);
    const float shade = std::clamp(0.64f + diffuse * 0.46f + curve * 0.19f, 0.54f, 1.23f);

    const float weight = 1.0f / land;
    // Let a continuous rim finish around each contour, including at a dirt trail.
    const float trail = surface.trail * trails * weight * (1 - std::clamp(slope,0.f,1.f));
    const float frost = snow * weight;
    const float t = std::clamp((std::sqrt(slope) - 0.57f) / 0.88f, 0.0f, 1.0f);
    // Fade back-facing slopes to grass and turn the grain around steep side walls.
    const float facing = (slopeX + slopeY) / std::sqrt(2 * slope + 0.001f);
    const float side = std::clamp((0.82f - std::abs(facing)) * 3.0f, 0.0f, 1.0f);
    const float ledge = t * t * (3 - 2 * t) * surface.exposure *
                        (1 - 0.55f * std::clamp(facing * 1.4f, 0.0f, 1.0f));
    const auto channel = [&](float sum, float soil, float ice, float rock, float granite) {
        const float base = std::lerp(sum * weight, std::lerp(soil, ice, frost), trail);
        return std::min(1.0f, std::lerp(base, std::lerp(rock, granite, frost), ledge * 0.42f) * shade / 255.0f);
    };
    color = {channel(color.r,162,138,151,119), channel(color.g,119,163,123,151),
             channel(color.b,83,177,113,180), 1.0f};
    // At a snow line, let the shared ground colour join the two rock materials.
    const float rock = std::max(ledge, rockTiles * weight * 0.65f) * std::abs(1 - 2 * frost);
    const float eastSlope = (slopeX - slopeY) / std::sqrt(2 * (1 + slope));
    return {surface.height, color, trail, rock, position, water, depth, shade, side, eastSlope};
}

const TerrainArt::GroundVertex& TileRenderer::lightingAt(Point corner) {
    auto& chunk = lighting[(corner.y / TILE_CHUNK_SIZE) * lightColumns + corner.x / TILE_CHUNK_SIZE];
    if (!chunk) chunk = std::make_unique<LightChunk>();
    auto& cached = (*chunk)[(corner.y % TILE_CHUNK_SIZE) * TILE_CHUNK_SIZE + corner.x % TILE_CHUNK_SIZE];
    if (cached.height < 0.0f) cached = TerrainArt::groundVertex(model, extent, corner);
    return cached;
}

void TileRenderer::render(float zoom, float ox, float oy, int width, int height) {
    // The playable terrain masks the backdrop, including the near slopes.
    mountains.render(renderer, model, extent, zoom, ox, oy, width, height, waterTime);
    if (!renderCachedGround(zoom, ox, oy, width, height)) {
        GroundPatch direct;
        renderGround(direct, zoom, ox, oy, width, height);
        visibleSlopes=std::move(direct.slopes);
        drawRelief(zoom,ox,oy);
        visibleTrees=std::move(direct.canopy);
        drawTrees(zoom,ox,oy);
    }
}

float TileRenderer::prepareGround(float zoom,float ox,float oy,int width,int height) {
    float progress=0;
    // A renderer without target textures falls back to the normal direct draw.
    return renderCachedGround(zoom,ox,oy,width,height,&progress) ? progress : 1.f;
}

bool TileRenderer::renderCachedGround(float zoom, float ox, float oy, int width, int height, float* progress) {
    // A village clock can advance while currents are stopped in economy mode.
    waterLight.set(light.sky,std::floor(waterTime*10),quality!=GameSettings::Economy);
    const auto deadline=progress ? SDL_GetTicksNS()+6500000 : 0;
    int ready=0,total=0;
    bool generated=false;
    // Fixed world grids let neighbouring zoom steps share the same ground.
    // Close views retain the character pixel grid; distant ones have separate
    // levels for untextured slopes and for water without foam.
    // Software rasterization pays for every off-screen triangle and scaled
    // texel. Keep its outermost level at native resolution on the overview.
    const bool software = SDL_strcmp(SDL_GetRendererName(renderer), SDL_SOFTWARE_RENDERER) == 0;
    const int size = software ? 96 : 256;
    const auto format = software ? SDL_PIXELFORMAT_RGBA32 : SDL_PIXELFORMAT_RGBA8888;
    float raster = 1.0f / WaterSurface::worldPixelSize;
    if (software && zoom <= 0.125f) raster = 0.1f;
    else if (zoom <= 0.16f) raster = 0.16f;
    else if (zoom <= 0.25f) raster = 0.25f;
    else if (software && zoom <= 0.4f) raster = 0.32f;
    if (quality==GameSettings::Economy) raster=std::min(raster,0.32f);
    if (quality==GameSettings::Balanced) raster=std::min(raster,0.4f);
    const int span = static_cast<int>(std::round(size / raster));
    if (zoom <= 0.5f) {
        ox = std::round(ox);
        oy = std::round(oy);
    }
    const float step = span * zoom;
    // A trunk just outside the viewport can still cast a shadow into it.
    const int margin=raster<.25f ? 8 : int(std::ceil(88*zoom));
    const int left = static_cast<int>(std::floor((-ox-margin)/step));
    const int top = static_cast<int>(std::floor((-oy-margin)/step));
    const auto tick = std::floor(waterTime * 10.0);
    auto* previous = SDL_GetRenderTarget(renderer);
    SDL_Color color;
    SDL_GetRenderDrawColor(renderer, &color.r, &color.g, &color.b, &color.a);
    ++frame;
    const float half = extent * TILE_HEIGHT * 0.5f;
    const auto prepare = [&](int x, int y, float distance, GroundPatch& patch) {
        patch.used = frame;
        if (!patch.texture) {
            patch.texture.reset(SDL_CreateTexture(renderer, format, SDL_TEXTUREACCESS_TARGET, size, size));
            if (!patch.texture) return false;
            SDL_SetTextureScaleMode(patch.texture.get(), SDL_SCALEMODE_NEAREST);
            // Interior patches fully cover their background.
            const bool edge = distance + span*0.75f + TileModel::maxElevation + 48 >= half;
            SDL_SetTextureBlendMode(patch.texture.get(), edge ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
        }
        if (patch.tick >= 0 && (patch.water.tileCount == 0 ||
            (patch.tick == tick && patch.lightRevision == waterLight.revision()))) return true;
        if (!SDL_SetRenderTarget(renderer, patch.texture.get())) return false;
        if (patch.tick < 0) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
            SDL_RenderClear(renderer);
            renderGround(patch, raster, float(-x*size), float(-y*size), size, size);
        } else {
            refreshWater(patch, raster);
        }
        patch.tick = tick;
        patch.lightRevision=waterLight.revision();
        return true;
    };

    // Finish all updates before submitting the texture copies in one batch.
    // The patch nearest the edge may contain a raised or overhanging tile.
    struct Visible { SDL_Texture* texture; SDL_FRect dst; };
    std::vector<Visible> visible;
    visibleTrees.clear();
    visibleSlopes.clear();
    for (int y = top; y*step+oy < height+margin; ++y) {
        const float dy = std::abs((y+0.5f)*span - half + TILE_HEIGHT*0.5f);
        for (int x = left; x*step+ox < width+margin; ++x) {
            const float dx = std::abs((x+0.5f)*span);
            const float distance = dx*0.5f + dy;
            if (distance > half + span*0.75f + TileModel::maxElevation + 48) continue;
            auto& patch = patches[{x,y,span}];
            if (progress) {
                ++total;
                if (patch.tick>=0) { ++ready; continue; }
                if (generated && SDL_GetTicksNS()>=deadline) continue;
                generated=true;
            }
            if (!prepare(x, y, distance, patch)) {
                SDL_SetRenderTarget(renderer, previous);
                SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
                patches.clear();
                return false;
            }
            if (progress) { ++ready; continue; }
            for (const auto& tree:patch.canopy) {
                const float cx=tree.foot.x*zoom+ox,cy=tree.foot.y*zoom+oy;
                if (cx>=-margin && cx<=width+margin && cy>=-margin && cy<=height+margin)
                    visibleTrees.push_back(tree);
            }
            if (quality!=GameSettings::Economy)
                visibleSlopes.insert(visibleSlopes.end(),patch.slopes.begin(),patch.slopes.end());
            // Round shared edges, never widths, so fractional zoom leaves no seams.
            const float sx = std::round(x*step+ox), sy = std::round(y*step+oy);
            visible.push_back({patch.texture.get(), {sx,sy,std::round((x+1)*step+ox)-sx,std::round((y+1)*step+oy)-sy}});
        }
    }
    SDL_SetRenderTarget(renderer, previous);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    if (progress) {
        *progress=total ? float(ready)/total : 1.f;
        return true;
    }
    for (const auto& patch : visible) {
        if (patch.dst.w > width || patch.dst.h > height)
            drawVisible(renderer, patch.texture, patch.dst, {0,0,float(width),float(height)});
        else SDL_RenderTexture(renderer, patch.texture, nullptr, &patch.dst);
    }

    drawRelief(zoom,ox,oy);
    drawTrees(zoom,ox,oy);

    // Bound the texture cache to 48 MiB or one viewport on larger displays.
    constexpr std::size_t bytes = 48u * 1024 * 1024;
    const std::size_t budget = bytes / (size * size * 4);
    if (patches.size() > budget && patches.size() > visible.size()) {
        std::vector<Uint64> ages;
        for (const auto& [key, patch] : patches) ages.push_back(patch.used);
        const auto cutoff = ages.end() - budget - 1;
        std::nth_element(ages.begin(), cutoff, ages.end());
        std::erase_if(patches, [&](const auto& entry) { return entry.second.used <= *cutoff && entry.second.used != frame; });
    }
    return true;
}

// The terrain cache contains the noon lighting. Only inclined faces need
// a correction for the east-west component of the current light direction.
void TileRenderer::drawRelief(float zoom,float ox,float oy) {
    const float change=(light.sky.cast.x-Daylight{}.cast.x)*light.sky.strength;
    if (visibleSlopes.empty() || std::abs(change)<.02f) return;
    SDL_BlendMode previous;
    SDL_GetRenderDrawBlendMode(renderer,&previous);
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    for (auto [x,y]:visibleSlopes) {
        const Point corners[]{{x,y},{x+1,y},{x+1,y+1},{x,y+1}};
        SDL_Vertex quad[4];
        for (int i=0;i<4;++i) {
            const auto& v=lightingAt(corners[i]);
            const float amount=change*v.eastSlope;
            const SDL_FPoint point{std::floor(v.position.x*zoom+ox+.5f),
                                   std::floor((v.position.y-v.height)*zoom+oy+.5f)};
            const auto tint=amount>0 ? SDL_FColor{1,.85f,.54f,.14f*amount} :
                                       SDL_FColor{.04f,.07f,.16f,-.27f*amount};
            quad[i]={point,tint,{}};
        }
        queueQuad(nullptr,quad,true);
    }
    flushGeometry();
    SDL_SetRenderDrawBlendMode(renderer,previous);
}

void TileRenderer::drawTrees(float zoom,float ox,float oy) {
    if (visibleTrees.empty()) return;
    std::sort(visibleTrees.begin(),visibleTrees.end(),[](auto a,auto b) {
        return a.foot.y==b.foot.y ? a.foot.x<b.foot.x : a.foot.y<b.foot.y;
    });
    const auto anchor=[&](TreeStamp tree) {
        return SDL_FPoint{std::floor(tree.foot.x*zoom+ox+.5f),std::floor(tree.foot.y*zoom+oy+.5f)};
    };
    SDL_Vertex quad[4];
    if (light.sky.strength>.02f) {
        for (auto tree:visibleTrees) {
            const SDL_FRect uv{(tree.art%6)/6.f,(tree.art/6)*.5f,1/6.f,.5f};
            VillageLight::projection(quad,uv,anchor(tree),48*zoom,46*zoom,light.sky,.36f);
            // Pixel edges must move by the same amount on both sides of the viewport.
            for (auto& vertex:quad) {
                vertex.position.x=std::floor(vertex.position.x+.5f);
                vertex.position.y=std::floor(vertex.position.y+.5f);
            }
            queueQuad(trees,quad);
        }
        flushGeometry();
    }
    const float size=std::round(48*zoom);
    for (auto tree:visibleTrees) {
        const auto p=anchor(tree);
        const SDL_FRect src{24.f*(tree.art%6),24.f*(tree.art/6),24,24};
        const SDL_FRect dst{std::floor(p.x-size/2+.5f),p.y-std::round(46*zoom),size,size};
        SDL_RenderTexture(renderer,trees,&src,&dst);
    }
}

// Hit-test the original MCP texels, including the spaces between branches.
std::optional<TileModel::Tree> TileRenderer::treeAt(SDL_FPoint projected) {
    if (!trees) return {};
    const auto tile=TileModel::worldToTile(projected.x,projected.y);
    std::optional<TileModel::Tree> hit;
    float depth=-1;
    for (int y=std::max(0,int(tile.y)-1);y<=std::min(extent-1,int(tile.y)+5);++y)
        for (int x=std::max(0,int(tile.x)-1);x<=std::min(extent-1,int(tile.x)+5);++x) {
            const auto t=model.tree(y*TILE_SIZE+x);
            if (!t) continue;
            const auto p=t->foot;
            const float bottom=p.y-model.getElevationAtWorld(p.x,p.y);
            const int u=int(std::floor((projected.x-p.x+24)/2));
            const int v=int(std::floor((projected.y-bottom+46)/2));
            if (u<0 || v<0 || u>=24 || v>=24 || bottom<depth) continue;
            Uint8 r,g,b,a;
            if (SDL_ReadSurfacePixel(treePixels.get(),24*(t->art%6)+u,24*(t->art/6)+v,&r,&g,&b,&a) && a) {
                hit=t;
                depth=bottom;
            }
        }
    return hit;
}

void TileRenderer::placeStairs(GroundPatch& patch,int x,int y,float zoom,float ox,float oy) {
    const auto mask=model.stairsAt(x,y);
    for (int bit : {1,2}) {
        if (!(mask&bit)) continue;
        const int dx=bit==1, dy=bit==2;
        const bool uphill=model.terrace(x,y)<model.terrace(x+dx,y+dy);
        const bool snow=model.getBiome(x,y)==Biome::SNOW || model.getBiome(x+dx,y+dy)==Biome::SNOW;
        const auto mid=TileModel::tileToWorld(x+dx*.5f,y+dy*.5f);
        const float h=model.getElevationAtWorld(mid.x,mid.y);
        const float w=std::round(72*zoom), height=std::round(48*zoom);
        const SDL_FRect dst{std::floor(mid.x*zoom+ox-w*.5f+.5f),
                            std::floor((mid.y-h)*zoom+oy-height*.5f+.5f),w,height};
        patch.stairs.push_back({{float((2*snow+uphill)*36),0,36,24},dst,
                                dy ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE});
    }
}

void TileRenderer::renderGround(GroundPatch& patch, float cameraZoom, float cameraOffsetX, float cameraOffsetY,
                                int screenWidth, int screenHeight) {
    for (auto& faces : cliffs) faces.clear();
    const float invTileW = 1.0f / (cameraZoom * (TILE_WIDTH / 2.0f));
    const float invTileH = 1.0f / (cameraZoom * (TILE_HEIGHT / 2.0f));

    auto screenToMap = [&](const float sx, const float sy) {
        const float normX = (sx - cameraOffsetX) * invTileW;
        const float normY = (sy - cameraOffsetY) * invTileH;
        return std::make_pair((normX + normY) / 2.0f, (normY - normX) / 2.0f);
    };

    auto tl = screenToMap(0, 0);
    auto tr = screenToMap(float(screenWidth), 0);
    // Raised tiles with their flat base below the viewport can still be visible.
    // Include tree crowns rooted just below this patch.
    const float lowerEdge = screenHeight + (TileModel::maxElevation + 48) * cameraZoom;
    auto bl = screenToMap(0, lowerEdge);
    auto br = screenToMap(float(screenWidth), lowerEdge);

    int minX = static_cast<int>(std::floor(std::min({tl.first, tr.first, bl.first, br.first})));
    int maxX = static_cast<int>(std::ceil(std::max({tl.first, tr.first, bl.first, br.first})));
    int minY = static_cast<int>(std::floor(std::min({tl.second, tr.second, bl.second, br.second})));
    int maxY = static_cast<int>(std::ceil(std::max({tl.second, tr.second, bl.second, br.second})));

    minX = std::max(minX - 1, 0);
    maxX = std::min(maxX + 1, extent - 1);
    minY = std::max(minY - 1, 0);
    maxY = std::min(maxY + 1, extent - 1);

    if (minX > maxX || minY > maxY) return;

    // Untextured shores and distant ground must write opaque pixels even if
    // the previous scene left the renderer in additive blending mode.
    SDL_BlendMode previousBlend;
    SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    const int stride = maxX - minX + 2;
    waterIndices.clear();

    const float leftCenter = -cameraOffsetX * invTileW - 2.0f;
    const float rightCenter = (screenWidth - cameraOffsetX) * invTileW + 2.0f;
    const float topCenter = -cameraOffsetY * invTileH - 2.0f;
    const float bottomCenter = (lowerEdge - cameraOffsetY) * invTileH + 1.0f;
    for (int ty = minY; ty <= maxY; ++ty) {
        // Intersect the row with both screen axes before looking up its tiles.
        const int first = std::max(minX, static_cast<int>(std::ceil(std::max(ty + leftCenter, topCenter - ty))));
        const int last = std::min(maxX, static_cast<int>(std::floor(std::min(ty + rightCenter, bottomCenter - ty))));
        for (int tx = first; tx <= last; ++tx) {
            g_tilesRendered++;
            const Biome biome = model.getBiome(tx, ty);
            const bool water = TileModel::isWaterBiome(biome);
            if (water) {
                // The extra rows for cliffs and trees cannot lift water into
                // the patch. Leave enough room for the rounded shoreline.
                if ((tx + ty - 1.5f) * (TILE_HEIGHT * 0.5f) * cameraZoom + cameraOffsetY >= screenHeight) continue;
                const bool river = biome != Biome::DEEP_WATER && model.isRiverTile(tx, ty);
                const auto style = river ? WaterSurface::Style::River : WaterSurface::Style::Shallow;
                if (waterTextures[static_cast<std::size_t>(style)]) {
                    if (waterIndices.empty()) waterIndices.assign(stride * (maxY-minY+2), -1);
                    addWater(patch.water, tx, ty, river, cameraZoom, cameraOffsetX, cameraOffsetY,
                             (ty-minY)*stride + tx-minX, stride);
                    continue;
                }
            }
            const std::array<Point, 4> corners{{{tx, ty}, {tx + 1, ty}, {tx + 1, ty + 1}, {tx, ty + 1}}};
            constexpr float materialWidth = WaterSurface::size * WaterSurface::worldPixelSize;
            SDL_Vertex vertices[4];
            Cliff front, side;
            const auto frontMaterial = biome == Biome::SNOW ? Frost : Rock;
            const auto sideMaterial = biome == Biome::SNOW ? FrostSide : RockSide;
            bool drawFront = false, drawSide = false, inclined = false;
            const bool textured = !water && cameraZoom > 0.25f;
            float rock = 0.0f, trail = 0.0f;
            bool bank = false;
            for (std::size_t i = 0; i < corners.size(); ++i) {
                const auto corner = corners[i];
                const auto& info = lightingAt(corner);
                const auto world = info.position;
                bank |= info.height == 0;
                inclined |= std::abs(info.eastSlope)>.025f;
                const float y = world.y - info.height;
                vertices[i].position = {world.x * cameraZoom + cameraOffsetX, y * cameraZoom + cameraOffsetY};
                vertices[i].color = water ? SDL_FColor{0.1f, 0.36f, 0.66f, 1} : info.color;
                vertices[i].tex_coord = {128.0f + world.x / materialWidth, 1.0f + world.y / materialWidth};
                if (textured) {
                    // Across a side wall a terrace spans the long axis of the diamond.
                    // The side sheets centre the same rock band in 44 rows instead of
                    // 24. This narrows the band without clipping UVs at tile corners.
                    const float v = 1.0f + (TileModel::maxElevation - info.height) / TileModel::terraceRise;
                    const float light = std::min(1.0f, info.light);
                    const float a = info.rock * (1 - info.side), b = info.rock * info.side;
                    front.vertices[i] = {vertices[i].position, {light, light, light, a}, {320 + world.x / 128, v}};
                    side.vertices[i] = {vertices[i].position, {light, light, light, b}, {world.y / 128, v}};
                    drawFront |= a > 0;
                    drawSide |= b > 0;
                    rock = std::max(rock, info.rock);
                    trail = std::max(trail, info.trail);
                }
            }
            if (textured && inclined && !bank) {
                // A shared face belongs to exactly one patch, even at a cliff.
                const float cx=(vertices[0].position.x+vertices[2].position.x)*.5f;
                const float cy=(vertices[0].position.y+vertices[2].position.y)*.5f;
                if (!patch.texture || (cx>=0 && cx<screenWidth && cy>=0 && cy<screenHeight))
                    patch.slopes.push_back({tx,ty});
            }
            queueQuad(textured ? landTexture : nullptr, vertices, !bank);
            if (drawFront) cliffs[frontMaterial].push_back(front);
            if (drawSide) cliffs[sideMaterial].push_back(side);
            if (bank && !water) {
                const Point neighbors[]{{tx,ty-1}, {tx+1,ty}, {tx,ty+1}, {tx-1,ty}};
                const auto shallows = [&](std::size_t i) {
                    const auto p = lightingAt(corners[i]).water;
                    return SDL_Vertex{{p.x * cameraZoom + cameraOffsetX, p.y * cameraZoom + cameraOffsetY},
                                      {0.17f, 0.54f, 0.63f, 1}, {}};
                };
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    const auto neighbor = neighbors[i];
                    if (neighbor.x < 0 || neighbor.y < 0 || neighbor.x >= extent || neighbor.y >= extent ||
                        !TileModel::isWaterBiome(model.getBiome(neighbor.x, neighbor.y))) continue;
                    const auto j = (i + 1) % corners.size();
                    const SDL_Vertex strip[]{vertices[i], vertices[j], shallows(j), shallows(i)};
                    queueQuad(nullptr, strip);
                }
            }
            if (stairArt && !water && model.stairsAt(tx,ty))
                placeStairs(patch,tx,ty,cameraZoom,cameraOffsetX,cameraOffsetY);
            else if (const auto tree=model.tree(ty*TILE_SIZE+tx)) {
                if (!trees) continue;
                const auto p=tree->foot;
                const float y=p.y-model.getElevationAtWorld(p.x,p.y);
                // Only the patch containing the root owns a dynamic tree.
                // At the furthest overview the whole tree is just a few pixels.
                if (cameraZoom>=.25f) {
                    const float u=p.x*cameraZoom+cameraOffsetX,v=y*cameraZoom+cameraOffsetY;
                    if (!patch.texture || (u>=0 && u<screenWidth && v>=0 && v<screenHeight))
                        patch.canopy.push_back({{p.x,y},tree->art});
                    continue;
                }
                const float size=std::round(48*cameraZoom);
                const SDL_FRect dst{std::floor(p.x*cameraZoom+cameraOffsetX-size*.5f+.5f),
                    std::floor((y-46)*cameraZoom+cameraOffsetY+.5f),size,size};
                patch.decorations.push_back({trees,dst,{24.f*(tree->art%6),24.f*(tree->art/6),24,24}});
            } else if (textured && cameraZoom > 0.26f && rock < 0.35f && trail <= 0.29f)
                placeDecoration(patch, tx, ty, biome, cameraZoom, cameraOffsetX, cameraOffsetY);
        }
    }
    std::stable_sort(patch.decorations.begin(),patch.decorations.end(),[](const auto& a,const auto& b) {
        return a.bounds.y+a.bounds.h<b.bounds.y+b.bounds.h;
    });
    // Keep front before side at bends, with one texture batch per material.
    for (std::size_t i = 0; i < cliffs.size(); ++i)
        if (cliffsArt[i])
            for (const auto& cliff : cliffs[i]) queueQuad(cliffsArt[i], cliff.vertices, true);
    flushGeometry();
    drawWater(patch.water, cameraZoom);
    SDL_SetRenderDrawBlendMode(renderer, previousBlend);
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    drawDecorations(patch);
}

void TileRenderer::refreshWater(const GroundPatch& patch, float zoom) {
    SDL_TextureAddressMode previousU, previousV;
    SDL_GetRenderTextureAddressMode(renderer, &previousU, &previousV);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_AUTO);
    g_tilesRendered += patch.water.tileCount;
    drawWater(patch.water, zoom);
    SDL_SetRenderTextureAddressMode(renderer, previousU, previousV);
    drawDecorations(patch);
}

void TileRenderer::addWater(WaterMesh& mesh, int tx, int ty, bool river, float zoom, float ox, float oy,
                            int index, int stride) {
    const Point corners[]{{tx, ty}, {tx+1, ty}, {tx+1, ty+1}, {tx, ty+1}};
    const int slots[]{index, index+1, index+stride+1, index+stride};
    int ids[4];
    bool shallow = false, deep = false;
    for (int i = 0; i < 4; ++i) {
        auto& id = waterIndices[slots[i]];
        if (id < 0) {
            const auto& info = lightingAt(corners[i]);
            const auto p = info.water;
            id = static_cast<int>(mesh.samples.size());
            mesh.samples.push_back({{p.x*zoom+ox,p.y*zoom+oy},p,{},info.depth});
        }
        auto& sample = mesh.samples[id];
        if (river && sample.velocity.x == 0 && sample.velocity.y == 0)
            sample.velocity = riverVelocityAtVertex(corners[i]);
        shallow |= sample.depth < 1;
        deep |= sample.depth > 0;
        ids[i] = id;
    }
    const auto append = [&](std::vector<int>& indices) {
        for (int i : {0,1,2,0,2,3}) indices.push_back(ids[i]);
    };
    if (river) append(mesh.river);
    else {
        if (shallow || !waterTextures[static_cast<std::size_t>(WaterSurface::Style::Deep)]) append(mesh.shallow);
        if (deep) append(mesh.deep);
    }
    ++mesh.tileCount;

    if (!foamTexture || zoom <= 0.16f) return;
    const auto center = TileModel::tileToWorld(float(tx), float(ty));
    const Point neighbors[]{{tx,ty-1}, {tx+1,ty}, {tx,ty+1}, {tx-1,ty}};
    for (int i = 0; i < 4; ++i) {
        const auto p = neighbors[i];
        if (p.x < 0 || p.y < 0 || p.x >= extent || p.y >= extent ||
            TileModel::isWaterBiome(model.getBiome(p.x,p.y))) continue;
        auto& banks = river ? mesh.banks : mesh.coast;
        banks.push_back({ids[i],ids[(i+1)%4],{center.x*zoom+ox,center.y*zoom+oy}});
    }
}

void TileRenderer::drawWater(const WaterMesh& mesh, float zoom) {
    using WaterSurface::Style;
    if (!mesh.tileCount) return;
    waterLight.apply(waterTextures,foamTexture);
    constexpr float patternWidth = WaterSurface::size * WaterSurface::worldPixelSize;
    const double tick = std::floor(waterTime * 10.0);
    const auto offset = [](double pixels) {
        return float(std::fmod(std::floor(pixels), WaterSurface::size)) * WaterSurface::worldPixelSize;
    };
    const SDL_FPoint drift{offset(tick*0.5), -offset(tick*0.2)};
    const auto uv = [&](int id, bool river, float age) {
        const auto& s = mesh.samples[id];
        const float dx = river ? s.velocity.x*age : drift.x;
        const float dy = river ? s.velocity.y*age : drift.y;
        return SDL_FPoint{(s.world.x-dx)/patternWidth, (s.world.y-dy)/patternWidth};
    };
    const auto layer = [&](Style style, const std::vector<int>& indices, float age, float opacity) {
        auto* texture = waterTextures[static_cast<std::size_t>(style)];
        if (!texture || indices.empty() || opacity <= 0) return;
        if (style == Style::River)
            SDL_SetTextureBlendMode(texture, opacity == 1 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        const int count = static_cast<int>(mesh.samples.size());
        batchVertices.resize(count);
        for (int i = 0; i < count; ++i) {
            const auto& sample = mesh.samples[i];
            const float alpha = style == Style::Deep ? sample.depth : opacity;
            batchVertices[i] = {sample.position,{1,1,1,alpha},uv(i,style == Style::River,age)};
        }
        SDL_RenderGeometry(renderer, texture, batchVertices.data(), count, indices.data(), static_cast<int>(indices.size()));
        batchVertices.clear();
    };
    const auto foam = [&](const std::vector<WaterMesh::Bank>& edges, bool river, float age, float opacity) {
        opacity *= std::clamp((zoom-0.16f)/0.09f, 0.0f, 1.0f);
        if (edges.empty() || opacity <= 0) return;
        const auto edgeVertex = [&](int id) {
            const auto p = uv(id, river, age);
            return SDL_Vertex{mesh.samples[id].position,{1,1,1,opacity},{p.x+p.y*0.45f,0}};
        };
        for (const auto& edge : edges) {
            const auto inset = [&](SDL_Vertex v) {
                v.position.x = std::lerp(v.position.x, edge.center.x, 0.56f);
                v.position.y = std::lerp(v.position.y, edge.center.y, 0.56f);
                v.tex_coord.y = 1;
                return v;
            };
            const auto a = edgeVertex(edge.a), b = edgeVertex(edge.b);
            const SDL_Vertex bank[]{a,b,inset(b),inset(a)};
            queueQuad(foamTexture, bank);
        }
    };
    layer(Style::Shallow, mesh.shallow, 0, 1);
    layer(Style::Deep, mesh.deep, 0, 1);
    // Stagger the two advection intervals so a layer resets while invisible.
    constexpr float cycle = 50;
    const float phase = float(std::fmod(tick,cycle)) / cycle;
    const float first = (phase-0.5f)*(cycle/10);
    const float other = phase < 0.5f ? phase+0.5f : phase-0.5f;
    const float second = (other-0.5f)*(cycle/10);
    const float blend = std::abs(2*phase-1);
    if (blend < 1) layer(Style::River, mesh.river, first, 1);
    layer(Style::River, mesh.river, second, blend);
    foam(mesh.coast, false, 0, 1);
    foam(mesh.banks, true, first, 1-blend);
    foam(mesh.banks, true, second, blend);
    flushGeometry();
}
