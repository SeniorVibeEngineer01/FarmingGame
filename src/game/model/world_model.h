#pragma once

#include <cmath>
#include <algorithm>
#include <functional>
#include <queue>
#include <vector>
#include "game/model/entities/player.h"
#include "game/core/consts.h"
#include "game/core/types.h"
#include "engine/utils/PerlinNoise.hpp"

class WorldModel {
public:
    enum class WaterKind : std::uint8_t { None, Sea, Lake, River };

    WorldModel(unsigned seed=storySeed) : worldSeed(seed),perlin(seed) {
        // Drainage only needs one elevation per logical map pixel during generation.
        std::vector<double> heights(gridWidth * gridHeight);
        pixels.resize(MAP_WIDTH * MAP_HEIGHT);
        generatePixelArtTerrain(heights);
        generateWaterways(heights);
    }

    ~WorldModel() {
        delete player;
    }

    void selectTile(const int worldX, const int worldY) {
        if (inBounds(worldX,worldY)) selection=selectionAt(worldX,worldY);
    }

    Selection selectionAt(int worldX,int worldY) const {
        if (!inBounds(worldX,worldY)) return {};

        // Snap to grid logic
        const int sx = worldX / PIXEL_SIZE * PIXEL_SIZE;
        const int sy = worldY / PIXEL_SIZE * PIXEL_SIZE;

        return {true,sx,sy,unpackColor(pixels[idx(sx,sy)]),worldSeed};
    }

    void setPixel(const int x, const int y, const int r, const int g, const int b, const int a) {
        if (!inBounds(x, y)) {
            return;
        }

        pixels[idx(x, y)] = packColor(r, g, b, a);
        dirty = true;
    }

    void setPixel(const int x, const int y, const int r, const int g, const int b) {
        setPixel(x, y, r, g, b, 255);
    }

    // Helper to pack into SDL_PIXELFORMAT_RGBA8888
    [[nodiscard]] static std::uint32_t packColor(const int r, const int g, const int b, const int a) {
        return (r << 24) | (g << 16) | (b << 8) | a;
    }

    static Color unpackColor(std::uint32_t packedColor) {
        Color color{};
        color.r = (packedColor >> 24) & 0xFF;
        color.g = (packedColor >> 16) & 0xFF;
        color.b = (packedColor >> 8) & 0xFF;
        color.a = packedColor & 0xFF;
        return color;
    }

    [[nodiscard]] const std::vector<uint32_t>& getPixels() const { return pixels; }
    [[nodiscard]] bool isDirty() const { return dirty; }
    void clearDirty() { dirty = false; }

    [[nodiscard]] const Selection& getSelection() const { return selection; }
    [[nodiscard]] const Player* getPlayer() const { return player; }

    [[nodiscard]] WaterKind getWaterKindAt(float x, float y) const {
        const int px = static_cast<int>(std::floor(x)), py = static_cast<int>(std::floor(y));
        if (!inBounds(px, py)) return WaterKind::None;
        return waterKinds[(py / PIXEL_SIZE) * gridWidth + px / PIXEL_SIZE];
    }

    [[nodiscard]] int getLakeIdAt(int x, int y) const {
        if (!inBounds(x, y)) return -1;
        return lakeIds[(y / PIXEL_SIZE) * gridWidth + x / PIXEL_SIZE];
    }

    [[nodiscard]] SDL_FPoint getRiverFlowAt(float x, float y) const {
        if (getWaterKindAt(x, y) != WaterKind::River) return {0, 0};
        const int gx = static_cast<int>(x) / PIXEL_SIZE, gy = static_cast<int>(y) / PIXEL_SIZE;
        const int next = downstream[gy * gridWidth + gx];
        float dx, dy;
        if (next >= 0) { dx = static_cast<float>(next % gridWidth - gx); dy = static_cast<float>(next / gridWidth - gy); }
        else { dx = gx == 0 ? -1.0f : gx == gridWidth - 1 ? 1.0f : 0.0f;
               dy = gy == 0 ? -1.0f : gy == gridHeight - 1 ? 1.0f : 0.0f; }
        const float length = std::hypot(dx, dy);
        return length > 0 ? SDL_FPoint{dx / length, dy / length} : SDL_FPoint{0, 0};
    }

    // The renderer also samples the unbounded height field just off the coast.
    // These are logical map cells, not selectable world coordinates.
    [[nodiscard]] double terrainHeight(int gx, int gy) const {
        const double nx = static_cast<double>(gx) / gridWidth;
        const double ny = static_cast<double>(gy) / gridHeight;
        const double height = perlin.normalizedOctave2D_01(nx * frequency, ny * frequency, octaves, persistence);
        if constexpr (gammaOffset != 1.0) return std::pow(std::clamp(height, 0.0, 1.0), gammaOffset);
        return height;
    }

private:
    static constexpr int gridWidth = MAP_WIDTH / PIXEL_SIZE;
    static constexpr int gridHeight = MAP_HEIGHT / PIXEL_SIZE;
    std::vector<WaterKind> waterKinds;
    std::vector<int> lakeIds;
    std::vector<int> downstream;
    Player* player = nullptr;
    Selection selection;
    std::vector<uint32_t> pixels;
    bool dirty = true;
    std::uint32_t worldSeed;
    siv::PerlinNoise perlin;

    void generatePixelArtTerrain(std::vector<double>& heights) {
        constexpr int gridW = MAP_WIDTH / PIXEL_SIZE;
        constexpr int gridH = MAP_HEIGHT / PIXEL_SIZE;
        for (int gy = 0; gy < gridH; ++gy) {
            for (int gx = 0; gx < gridW; ++gx) {
                const double height = terrainHeight(gx, gy);
                SDL_Color pixelColor;

                // Water
                if (height < seaLevel - 0.03) {
                    pixelColor = DEEP_WATER;
                } else if (height < seaLevel) {
                    pixelColor = SHALLOW_WATER;
                }
                // Coast
                else if (height < seaLevel + 0.03) {
                    pixelColor = SAND;
                }
                // Grass
                else if (height < 0.60) {
                    pixelColor = GRASS;
                } else if (height < 0.70) {
                    pixelColor = FOREST;
                }
                // Highlands
                else if (height < 0.80) {
                    pixelColor = DIRT;
                } else if (height < 0.90) {
                    pixelColor = ROCK;
                } else {
                    pixelColor = SNOW;
                }

                // Fill chunky block
                const int px = gx * PIXEL_SIZE;
                const int py = gy * PIXEL_SIZE;
                fillBlock(px, py, pixelColor.r, pixelColor.g, pixelColor.b, pixelColor.a);

                heights[gy * gridW + gx] = height;
            }

            // After generating, we mark the texture as dirty so we update it
            dirty = true;
        }
    }

    void generateWaterways(const std::vector<double>& heights) {
        const int count = gridWidth * gridHeight;
        waterKinds.assign(count, WaterKind::None);
        downstream.assign(count, -1);
        auto height = [&](int cell) { return heights[cell]; };
        for (int cell = 0; cell < count; ++cell) {
            if (height(cell) < seaLevel) waterKinds[cell] = WaterKind::Lake;
        }
        // Only water connected to the map edge is ocean. Enclosed bodies stay lakes.
        std::vector<int> ocean;
        auto seedOcean = [&](int cell) {
            if (waterKinds[cell] == WaterKind::Lake) { waterKinds[cell] = WaterKind::Sea; ocean.push_back(cell); }
        };
        for (int y = 0; y < gridHeight; ++y) { seedOcean(y * gridWidth); seedOcean(y * gridWidth + gridWidth - 1); }
        for (int x = 0; x < gridWidth; ++x) { seedOcean(x); seedOcean((gridHeight - 1) * gridWidth + x); }
        auto neighbors = [&](int cell, auto visit) {
            const int x = cell % gridWidth, y = cell / gridWidth;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                if ((dx == 0 && dy == 0) || x + dx < 0 || y + dy < 0 || x + dx >= gridWidth || y + dy >= gridHeight) continue;
                visit((y + dy) * gridWidth + x + dx);
            }
        };
        for (size_t i = 0; i < ocean.size(); ++i) neighbors(ocean[i], seedOcean);

        // Give each enclosed basin one animation ID using the same connectivity as the sea.
        lakeIds.assign(count, -1);
        std::vector<int> basin;
        int lakeId = 0;
        for (int cell = 0; cell < count; ++cell) {
            if (waterKinds[cell] != WaterKind::Lake || lakeIds[cell] >= 0) continue;
            basin.assign(1, cell);
            lakeIds[cell] = lakeId;
            for (size_t i = 0; i < basin.size(); ++i) {
                neighbors(basin[i], [&](int next) {
                    if (waterKinds[next] != WaterKind::Lake || lakeIds[next] >= 0) return;
                    lakeIds[next] = lakeId;
                    basin.push_back(next);
                });
            }
            ++lakeId;
        }

        // Priority-flood drainage: route every cell toward water or the map edge,
        // filling small depressions for routing only. Parents are already visited,
        // so rivers cannot form cycles or reverse direction randomly between cells.
        std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<>> frontier;
        std::vector<bool> visited(count, false);
        std::vector<int> order;
        order.reserve(count);
        for (int cell = 0; cell < count; ++cell) {
            const int x = cell % gridWidth, y = cell / gridWidth;
            visited[cell] = waterKinds[cell] != WaterKind::None || x == 0 || y == 0
                         || x == gridWidth - 1 || y == gridHeight - 1;
        }
        // Seeds surrounded by other seeds cannot discover a land cell.
        for (int cell = 0; cell < count; ++cell) {
            if (!visited[cell]) continue;
            bool bordersLand = false;
            neighbors(cell, [&](int next) { bordersLand |= !visited[next]; });
            if (bordersLand) frontier.emplace(height(cell), cell);
        }
        while (!frontier.empty()) {
            const auto [level, cell] = frontier.top(); frontier.pop();
            order.push_back(cell);
            neighbors(cell, [&](int next) {
                if (visited[next]) return;
                visited[next] = true;
                downstream[next] = cell;
                frontier.emplace(std::max(level, height(next)), next);
            });
        }
        std::vector<int> catchment(count, 1);
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            const int cell = *it;
            if (downstream[cell] >= 0) catchment[downstream[cell]] += catchment[cell];
            if (waterKinds[cell] != WaterKind::None || catchment[cell] < 180) continue;
            waterKinds[cell] = WaterKind::River;
            // Rivers have their own restrained blue-green tone, distinct from sea depth.
            fillBlock(cell % gridWidth * PIXEL_SIZE, cell / gridWidth * PIXEL_SIZE, 34, 110, 164, 255);
        }
    }

    void fillBlock(const int x0, const int y0, const int r, const int g, const int b, const int a) {
         const auto color = packColor(r, g, b, a);
         for (int y = 0; y < PIXEL_SIZE; ++y)
             std::fill_n(pixels.data() + idx(x0, y0 + y), PIXEL_SIZE, color);
         dirty = true;
     }

};
