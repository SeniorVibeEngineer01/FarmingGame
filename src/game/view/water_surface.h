#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "game/model/day_cycle.h"
#include "engine/view/water_sprites.h"

namespace WaterSurface {

enum class Style { Deep, Shallow, River };
inline constexpr int size = 256;
inline constexpr float worldPixelSize = 2.0f;
inline constexpr int foamDepth = 8;
using Surface = std::array<std::uint32_t, size * size>;

inline constexpr std::uint32_t rgba(SDL_Color color) {
    return (std::uint32_t{color.r} << 24) | (std::uint32_t{color.g} << 16)
         | (std::uint32_t{color.b} << 8) | color.a;
}

inline float noise(float x, float y, int columns, int rows) {
    const float sx = x * columns, sy = y * rows;
    const int x0 = static_cast<int>(std::floor(sx)), y0 = static_cast<int>(std::floor(sy));
    const float fx = sx - x0, fy = sy - y0;
    const float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    const auto value = [&](int gx, int gy) {
        gx = (gx % columns + columns) % columns;
        gy = (gy % rows + rows) % rows;
        return (WaterSprites::hashCell(gx + 17, gy + 31) >> 24) / 255.0f;
    };
    return std::lerp(std::lerp(value(x0, y0), value(x0 + 1, y0), u),
                     std::lerp(value(x0, y0 + 1), value(x0 + 1, y0 + 1), u), v);
}

inline constexpr std::array<WaterSprites::SurfaceFrame, 3> crests{{
    {{ ".............", "......1......", "...123321.11.", ".12122111....", "....11......." }},
    {{ ".............", ".....111.....", "..1122233321.", "...112211.11.", ".......1....." }},
    {{ ".............", "....11221....", "..123321.112.", ".11211.....1.", "............." }},
}};

Surface makeSurface(Style style, bool drawMarks = true);

inline const Surface& pattern(Style style) {
    static const std::array surfaces{makeSurface(Style::Deep), makeSurface(Style::Shallow), makeSurface(Style::River)};
    return surfaces[static_cast<std::size_t>(style)];
}

inline std::uint32_t sample(Style style, int x, int y) {
    const auto wrap = [](int value) { return static_cast<unsigned>(value) % size; };
    return pattern(style)[wrap(y) * size + wrap(x)];
}

inline std::uint32_t sampleSeaBase(bool deep, int x, int y) {
    static const auto deepSurface = makeSurface(Style::Deep, false);
    static const auto shallowSurface = makeSurface(Style::Shallow, false);
    return (deep ? deepSurface : shallowSurface)[(y % size) * size + x % size];
}

inline constexpr std::array<SDL_Color,5> foamColors{{
    {221,246,241,220},{124,211,221,188},{38,135,174,133},{101,195,210,128},{}
}};

inline int bankTone(int x, int depth) {
    const float u = x / static_cast<float>(size);
    const float crest = 1.8f + noise(u, 0.1f, 53, 4) * 3.0f;
    const float patches = noise(u + 0.15f, depth * 0.09f, 43, 5);
    const float breaks = noise(u + 0.41f, depth * 0.15f, 107, 7);
    if (std::abs(depth - crest) < 1.7f) {
        if (patches > 0.59f && breaks > 0.40f) return 0;
        if (patches > 0.39f && breaks > 0.29f) return 1;
    }
    if (depth < crest + 1.0f && patches > 0.3f) return 2;
    if (depth < foamDepth - 1 && patches > 0.62f && breaks > 0.74f) return 3;
    return 4;
}

inline SDL_Color bankFoam(int x, int depth) {
    return foamColors[bankTone(x,depth)];
}

inline SDL_Texture* makeTexture(SDL_Renderer* renderer, const std::uint32_t* pixels, int height, SDL_BlendMode blend) {
    auto* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STATIC, size, height);
    if (texture) {
        SDL_UpdateTexture(texture, nullptr, pixels, size * sizeof(*pixels));
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, blend);
    }
    return texture;
}

inline SDL_Texture* makeFoamTexture(SDL_Renderer* renderer) {
    std::array<std::uint32_t, size * foamDepth> pixels;
    for (int y = 0; y < foamDepth; ++y)
        for (int x = 0; x < size; ++x)
            pixels[y * size + x] = rgba(bankFoam(x, y));
    return makeTexture(renderer, pixels.data(), foamDepth, SDL_BLENDMODE_BLEND);
}

// The isometric view has its own mutable textures. The world map and menu
// keep the shared, immutable daytime patterns.
class Lighting {
public:
    Lighting();
    void set(const Daylight& sky, double tick, bool reflections);
    void apply(const std::array<SDL_Texture*,3>& water, SDL_Texture* foam);
    unsigned revision() const { return version; }

private:
    // Each MCP ramp holds seven tones per material, four foam colors and a glint.
    using Ramp=std::array<SDL_Color,26>;
    std::array<Ramp,4> ramps{};
    struct Glint { int offset; Uint8 intensity; };
    std::array<std::vector<Glint>,8> frames;
    int night=0, twilight=0, frame=-1;
    unsigned version=0;
    bool available=false, pending=false;
};

} // namespace WaterSurface
