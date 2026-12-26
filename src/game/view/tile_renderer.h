#pragma once
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>
#include "game/view/water_surface.h"
#include "game/view/terrain_art.h"
#include "game/view/mountain_range.h"
#include "game/view/village_light.h"
#include "game/model/tile_model.h"
#include "game/model/game_settings.h"
extern uint32_t g_tilesRendered;
class TileRenderer {
public:
    VillageLight light;
    TileRenderer(SDL_Renderer* renderer, TileModel& model, int extent = TILE_SIZE)
            : light(renderer), renderer(renderer), model(model), extent(extent) {
        using WaterSurface::Style;
        for (const auto style : {Style::Deep, Style::Shallow, Style::River}) {
            waterTextures[static_cast<std::size_t>(style)] = WaterSurface::makeTexture(
                renderer, WaterSurface::pattern(style).data(), WaterSurface::size,
                style == Style::Shallow ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        }
        foamTexture = WaterSurface::makeFoamTexture(renderer);
        landTexture = TerrainArt::ground(renderer);
        stairArt=IMG_LoadTexture(renderer,getAssetPath("assets/terrain_stairs.png").c_str());
        if (stairArt) SDL_SetTextureScaleMode(stairArt,SDL_SCALEMODE_NEAREST);
        cliffsArt = {IMG_LoadTexture(renderer, getAssetPath("assets/terrain_ledge.png").c_str()),
                     IMG_LoadTexture(renderer, getAssetPath("assets/terrain_frost.png").c_str()),
                     IMG_LoadTexture(renderer, getAssetPath("assets/terrain_ledge_side.png").c_str()),
                     IMG_LoadTexture(renderer, getAssetPath("assets/terrain_frost_side.png").c_str())};
        for (auto* texture : cliffsArt) {
            if (!texture) continue;
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        }
        treePixels.reset(IMG_Load(getAssetPath("assets/village_trees.png").c_str()));
        if (treePixels) {
            trees=SDL_CreateTextureFromSurface(renderer,treePixels.get());
            if (trees) SDL_SetTextureScaleMode(trees,SDL_SCALEMODE_NEAREST);
        }
        props = {TerrainArt::makeProp(renderer, TerrainArt::flowers),
                 TerrainArt::makeProp(renderer, TerrainArt::stone)};
    }

    TileRenderer(const TileRenderer&) = delete;
    TileRenderer& operator=(const TileRenderer&) = delete;

    ~TileRenderer() {
        for (auto* texture : waterTextures) if (texture) SDL_DestroyTexture(texture);
        if (foamTexture) SDL_DestroyTexture(foamTexture);
        if (landTexture) SDL_DestroyTexture(landTexture);
        if (stairArt) SDL_DestroyTexture(stairArt);
        if (trees) SDL_DestroyTexture(trees);
        for (auto* texture : cliffsArt) if (texture) SDL_DestroyTexture(texture);
        for (const auto& prop : props) if (prop.texture) SDL_DestroyTexture(prop.texture);
    }

    void setQuality(GameSettings::Quality value) { quality=value; }
    void update(double dt) { if (quality!=GameSettings::Economy) waterTime += std::max(0.0, dt); }

    void reserveGround(SDL_FRect area) {
        clearings.push_back(area);
        invalidateFoliage(area);
    }

    std::optional<TileModel::Tree> treeAt(SDL_FPoint projected);
    void invalidateFoliage(SDL_FRect area) {
        std::erase_if(patches, [&](const auto& entry) {
            const auto [x,y,span] = entry.first;
            if (entry.second.decorations.empty() && entry.second.canopy.empty()) return false;
            const SDL_FRect bounds{float(x*span-40),float(y*span-40),float(span+80),float(span+80)};
            return SDL_HasRectIntersectionFloat(&area, &bounds);
        });
    }

    void render(float zoom, float ox, float oy, int width, int height);
    float prepareGround(float zoom,float ox,float oy,int width,int height);

private:
    GameSettings::Quality quality=GameSettings::High;
    MountainRange mountains;
    double waterTime = 0.0;
    WaterSurface::Lighting waterLight;
    std::array<SDL_Texture*, 3> waterTextures{};
    SDL_Texture* foamTexture = nullptr;
    std::unordered_map<std::uint32_t, SDL_FPoint> riverVelocities;
    SDL_Texture* landTexture = nullptr;
    enum CliffMaterial { Rock, Frost, RockSide, FrostSide, CliffCount };
    SDL_Texture* stairArt=nullptr;
    std::array<SDL_Texture*,CliffCount> cliffsArt{};
    SDL_Texture* trees=nullptr;
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> treePixels{nullptr,SDL_DestroySurface};
    std::array<TerrainArt::Prop,2> props{};
    std::vector<SDL_FRect> clearings;
    // Adjacent water tiles share both their projected corners and currents.
    // Only UVs and layer opacity change between animation ticks.
    struct WaterMesh {
        struct Sample { SDL_FPoint position, world, velocity; float depth; };
        struct Bank { int a, b; SDL_FPoint center; };
        std::vector<Sample> samples;
        std::vector<int> shallow, deep, river;
        std::vector<Bank> coast, banks;
        int tileCount = 0;
    };
    std::vector<int> waterIndices;
    void addWater(WaterMesh& mesh, int tx, int ty, bool river, float zoom, float ox, float oy,
                  int index, int stride);
    void drawWater(const WaterMesh& mesh, float zoom);
    struct Decoration { SDL_Texture* texture; SDL_FRect bounds; SDL_FRect source{}; };
    struct Cliff { SDL_Vertex vertices[4]; };
    std::array<std::vector<Cliff>,CliffCount> cliffs;

    struct TreeStamp { SDL_FPoint foot; int art; };
    std::vector<TreeStamp> visibleTrees;
    std::vector<Point> visibleSlopes;
    void drawRelief(float zoom,float ox,float oy);
    void drawTrees(float zoom,float ox,float oy);
    struct GroundPatch {
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
        WaterMesh water;
        struct Stair { SDL_FRect src,dst; SDL_FlipMode flip; };
        std::vector<Stair> stairs;
        std::vector<Decoration> decorations;
        std::vector<TreeStamp> canopy;
        std::vector<Point> slopes;
        double tick = -1;
        unsigned lightRevision=0;
        Uint64 used = 0;
    };
    std::map<std::array<int,3>, GroundPatch> patches;
    Uint64 frame = 0;
    bool renderCachedGround(float zoom, float ox, float oy, int width, int height, float* progress=nullptr);

    // The light at a corner depends only on the world. Keep visited chunks
    // across camera moves and zoom levels, including the last row of vertices.
    static constexpr int lightColumns = TILE_SIZE / TILE_CHUNK_SIZE + 1;
    using LightChunk = std::array<TerrainArt::GroundVertex, TILE_CHUNK_SIZE * TILE_CHUNK_SIZE>;
    std::array<std::unique_ptr<LightChunk>, lightColumns * lightColumns> lighting{};
    SDL_Texture* batchTexture = nullptr;
    std::vector<SDL_Vertex> batchVertices;
    std::vector<int> batchIndices;

    void flushGeometry() {
        if (batchVertices.empty()) return;
        SDL_RenderGeometry(renderer, batchTexture, batchVertices.data(), static_cast<int>(batchVertices.size()),
                           batchIndices.data(), static_cast<int>(batchIndices.size()));
        batchVertices.clear();
        batchIndices.clear();
    }

    void queueQuad(SDL_Texture* texture, const SDL_Vertex (&vertices)[4], bool smooth = false) {
        if (texture != batchTexture || batchVertices.size() >= 8192) flushGeometry();
        batchTexture = texture;
        const int start = static_cast<int>(batchVertices.size());
        batchVertices.insert(batchVertices.end(), vertices, vertices + 4);
        if (smooth) {
            // Keep the original height diagonal but interpolate colour from both axes.
            SDL_Vertex center{};
            for (const auto& v : vertices) {
                center.color.r += v.color.r * 0.25f;
                center.color.g += v.color.g * 0.25f;
                center.color.b += v.color.b * 0.25f;
                center.color.a += v.color.a * 0.25f;
            }
            const auto middle = [](SDL_FPoint a, SDL_FPoint b) {
                return SDL_FPoint{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
            };
            center.position = middle(vertices[0].position, vertices[2].position);
            center.tex_coord = middle(vertices[0].tex_coord, vertices[2].tex_coord);
            batchVertices.push_back(center);
            for (int corner : {0,1,4, 1,2,4, 2,3,4, 3,0,4}) batchIndices.push_back(start + corner);
        } else {
            for (int corner : {0, 1, 2, 0, 2, 3}) batchIndices.push_back(start + corner);
        }
    }

    void renderGround(GroundPatch& patch, float zoom, float ox, float oy, int width, int height);
    void refreshWater(const GroundPatch& patch, float zoom);

    const TerrainArt::GroundVertex& lightingAt(Point corner);

    void placeDecoration(GroundPatch& patch, int tx, int ty, Biome biome, float zoom, float ox, float oy) {
        const auto hash = WaterSprites::hashCell(tx, ty);
        const bool forest = biome == Biome::FOREST || biome == Biome::SNOW;
        const bool grass = biome == Biome::GRASS || forest;
        const TerrainArt::Prop* prop = nullptr;
        if (grass && hash % 11 == 0) prop = &props[0];
        else if (hash % 29 == 0) prop = &props[1];
        if (!prop || !prop->texture) return;
        const float dx = ((hash >> 8) % 5) * 0.09f - 0.18f;
        const float dy = ((hash >> 16) % 5) * 0.09f - 0.18f;
        const auto foot = TileModel::tileToWorld(tx + dx, ty + dy);
        const float height = model.getElevationAtWorld(foot.x, foot.y);
        const float scale = 1.7f + ((hash >> 22) % 4) * 0.17f;
        const SDL_FRect bounds{foot.x-prop->width*scale/2,foot.y-height-prop->height*scale,
                               prop->width*scale,prop->height*scale};
        for (const auto& area : clearings)
            if (SDL_HasRectIntersectionFloat(&area,&bounds)) return;
        const float size = scale * zoom;
        const float w = std::round(prop->width * size), h = std::round(prop->height * size);
        // Use the same tie break on either side of a patch boundary.
        const SDL_FRect dst{std::floor(foot.x * zoom + ox - w * 0.5f + 0.5f),
                            std::floor((foot.y - height) * zoom + oy - h + 0.5f),w,h};
        patch.decorations.push_back({prop->texture, dst});
    }

    void placeStairs(GroundPatch& patch,int x,int y,float zoom,float ox,float oy);

    void drawDecorations(const GroundPatch& patch) {
        for (const auto& prop : patch.decorations)
            SDL_RenderTexture(renderer, prop.texture, prop.source.w ? &prop.source : nullptr, &prop.bounds);
        for (const auto& s:patch.stairs)
            SDL_RenderTextureRotated(renderer,stairArt,&s.src,&s.dst,0,nullptr,s.flip);
    }

    SDL_FPoint riverVelocityAtVertex(Point corner) {
        const auto key = static_cast<std::uint32_t>(corner.y * (TILE_SIZE + 1) + corner.x);
        auto [entry, inserted] = riverVelocities.try_emplace(key);
        if (inserted) entry->second = model.riverVelocityAtTile(corner.x - 0.5f, corner.y - 0.5f);
        return entry->second;
    }

    SDL_Renderer* renderer;
    TileModel& model;
    int extent;
};
