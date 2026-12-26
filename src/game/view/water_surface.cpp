#include "water_surface.h"
#include "game/core/consts.h"
#include <SDL3_image/SDL_image.h>
#include <memory>

namespace WaterSurface {

namespace {

using ToneMap = std::array<std::uint8_t, size * size>;

ToneMap makeTones(bool flowing) {
    ToneMap tones;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = x / static_cast<float>(size), v = y / static_cast<float>(size);
            const float bend = (noise(u + 0.21f, v, 10, 12) - 0.5f) * (flowing ? 0.021f : 0.055f);
            const float swells = noise(u, v + bend, flowing ? 9 : 14, flowing ? 38 : 36);
            const float brokenCrests = noise(u + 0.37f, v + bend, 35, 63);
            const float grains = noise(u, v, 97, 121);
            const float elevation = 0.63f * swells + 0.27f * brokenCrests + 0.10f * grains;
            const auto tone = std::clamp(static_cast<int>((elevation - 0.21f) * 6.7f), 0, 3);
            tones[y * size + x] = static_cast<std::uint8_t>(tone);
        }
    }
    return tones;
}

const ToneMap& calmTones() {
    static const auto tones = makeTones(false);
    return tones;
}

const ToneMap& riverTones() {
    static const auto tones = makeTones(true);
    return tones;
}

ToneMap addMarks(bool flowing) {
    constexpr std::array<WaterSprites::SurfaceFrame, 3> streaks{{
        {{ ".............", ".......111...", "..1122233321.", ".1122111.....", ".....1......." }},
        {{ ".............", "....11...11..", "..1122333321.", "...1112211...", "............." }},
        {{ ".............", "......1111...", "...122332211.", ".1112211.....", "...11........" }},
    }};
    ToneMap pixels=flowing ? riverTones() : calmTones();
    // Draw irregular groups of stepped crests on top of the quieter base bands.
    const auto& marks = flowing ? streaks : crests;
    const int spacing = flowing ? 16 : 24;
    for (int y = 0; y < size; y += spacing) {
        for (int x = 0; x < size; x += 24) {
            const auto hash = WaterSprites::hashCell(x + 41, y + 19);
            if ((hash & 7u) == 0) continue;
            const int left = x + static_cast<int>((hash >> 8) % 17);
            const int top = y + static_cast<int>((hash >> 16) % spacing);
            const auto& mark = marks[(hash >> 24) % marks.size()];
            WaterSprites::forEachPixel(mark, (hash & 8u) != 0, [&](int px, int py, int tone) {
                pixels[((top + py) % size) * size + (left + px) % size] = Uint8(4 + tone);
            });
        }
    }
    return pixels;
}

const ToneMap& markedTones(Style style) {
    static const ToneMap calm=addMarks(false);
    static const ToneMap river=addMarks(true);
    return style==Style::River ? river : calm;
}

} // namespace

Surface makeSurface(Style style, bool drawMarks) {
    constexpr std::array<SDL_Color, 7> deep{{
        {11, 31, 67, 255}, {13, 39, 81, 255}, {16, 47, 92, 255}, {20, 56, 103, 255},
        {24, 65, 113, 255}, {37, 87, 136, 255}, {55, 112, 155, 255}
    }};
    constexpr std::array<SDL_Color, 7> shallow{{
        {17, 78, 130, 255}, {20, 88, 141, 255}, {23, 97, 151, 255}, {28, 109, 162, 255},
        {32, 122, 174, 255}, {54, 147, 192, 255}, {90, 175, 208, 255}
    }};
    constexpr std::array<SDL_Color, 7> river{{
        {17, 78, 129, 255}, {21, 92, 143, 255}, {23, 105, 155, 255}, {27, 116, 166, 255},
        {33, 130, 176, 255}, {58, 161, 200, 255}, {112, 199, 218, 255}
    }};
    const auto& colors = style == Style::River ? river : style == Style::Deep ? deep : shallow;
    const bool flowing = style == Style::River;
    Surface pixels;
    const auto& tones = drawMarks ? markedTones(style) : flowing ? riverTones() : calmTones();
    for (std::size_t i = 0; i < tones.size(); ++i)
        pixels[i] = rgba(colors[tones[i]]);
    return pixels;
}

Lighting::Lighting() {
    // pixelart sheet: 3 columns of 128 x 65. The first row contains four
    // palette strips. The other 64 rows are the animated reflection mask.
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> sheet(
        IMG_Load(getAssetPath("assets/water_light.png").c_str()),SDL_DestroySurface);
    constexpr int width=128, height=64;
    if (!sheet || sheet->w!=3*width || sheet->h!=3*(height+1)) return;
    for (int i=0;i<4;++i) for (int j=0;j<26;++j) {
        auto& c=ramps[i][j];
        if (!SDL_ReadSurfacePixel(sheet.get(),i*26+j,0,&c.r,&c.g,&c.b,&c.a) || !c.a) return;
    }
    for (int f=0;f<int(frames.size());++f) {
        for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
            SDL_Color c;
            if (!SDL_ReadSurfacePixel(sheet.get(),f%3*width+x,f/3*(height+1)+1+y,&c.r,&c.g,&c.b,&c.a)) return;
            if (!c.a) continue;
            for (int sy=y;sy<size;sy+=height) for (int sx=x;sx<size;sx+=width)
                frames[f].push_back({sy*size+sx,c.r});
        }
    }
    available=true;
}

void Lighting::set(const Daylight& sky, double tick, bool reflections) {
    if (!available) return;
    // The animation runs at 5 fps, independent of the slow solar cycle.
    // Quantize only the palette, not the clock that drives the rest of the world.
    const int nextFrame=reflections ? int(std::fmod(tick/2,frames.size())) : -1;
    const int nextNight=int(std::round(128*sky.night));
    const int nextTwilight=int(std::round(128*sky.warmth))*(sky.west>0 ? 1 : -1);
    if (frame==nextFrame && night==nextNight && twilight==nextTwilight) return;
    frame=nextFrame;
    night=nextNight;
    twilight=nextTwilight;
    pending=true;
    ++version;
}

void Lighting::apply(const std::array<SDL_Texture*,3>& water, SDL_Texture* foam) {
    // Lazy update: a dry viewport never uploads water textures. The same
    // 256-pixel patterns drive both the river advection and the sea drift.
    if (!pending) return;
    pending=false;
    const float dark=night/128.f, gold=std::abs(twilight)/128.f;
    Ramp colors;
    for (size_t i=0;i<colors.size();++i) {
        const auto channel=[&](Uint8 SDL_Color::*value) {
            const float base=std::lerp(float(ramps[0][i].*value),float(ramps[3][i].*value),dark);
            return Uint8(std::round(std::lerp(base,float(ramps[twilight>0 ? 2 : 1][i].*value),gold)));
        };
        colors[i]={channel(&SDL_Color::r),channel(&SDL_Color::g),channel(&SDL_Color::b),255};
    }
    // A sparse additive mask travels with each wave instead of the camera.
    // Bake it into the material to avoid another geometry pass at wide zooms.
    const auto sparkle=colors.back();
    const float power=(.27f+.24f*dark+.34f*gold)/255.f;
    Surface pixels;
    for (size_t style=0;style<water.size();++style) {
        if (!water[style]) continue;
        const auto& tones=markedTones(static_cast<Style>(style));
        std::array<uint32_t,7> ramp;
        for (size_t i=0;i<ramp.size();++i) ramp[i]=rgba(colors[style*7+i]);
        for (size_t i=0;i<tones.size();++i) pixels[i]=ramp[tones[i]];
        if (frame>=0) for (const auto& glint:frames[frame]) {
            auto base=colors[style*7+tones[glint.offset]];
            const float amount=glint.intensity*power;
            base.r=Uint8(std::min(255.f,base.r+amount*sparkle.r));
            base.g=Uint8(std::min(255.f,base.g+amount*sparkle.g));
            base.b=Uint8(std::min(255.f,base.b+amount*sparkle.b));
            pixels[glint.offset]=rgba(base);
        }
        SDL_UpdateTexture(water[style],nullptr,pixels.data(),size*sizeof(uint32_t));
    }
    if (foam) {
        static const auto bank=[] {
            std::array<int,size*foamDepth> result;
            for (int i=0;i<int(result.size());++i) result[i]=bankTone(i%size,i/size);
            return result;
        }();
        for (size_t i=0;i<bank.size();++i) {
            const int tone=bank[i];
            auto c=colors[21+tone];
            c.a=foamColors[tone].a;
            pixels[i]=rgba(c);
        }
        SDL_UpdateTexture(foam,nullptr,pixels.data(),size*sizeof(uint32_t));
    }
}

} // namespace WaterSurface
