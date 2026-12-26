#pragma once

#include <algorithm>
#include <cmath>

// Pixelart MCP, morgenhain-last-bell-26 / lastbell. Horizontal positions of
// the five control tracks from inspect_batch, with constant ends trimmed.
// Interpolate in real time so 25 Hz keyframes also work at high refresh rates.
namespace DefeatShot {
inline constexpr double fps=25, contact=30, film=67;
inline constexpr unsigned char pan[]{0,1,6,13,22,34,48,64,81,98,116,134,151,167,182,196,209,220,229,237,244,249,252,254,255};
inline constexpr unsigned char zoom[]{0,0,0,0,0,0,2,4,8,13,19,26,35,45,56,69,83,97,112,128,143,158,172,186,199,210,220,229,236,242,247,251,253,255,255};
inline constexpr unsigned char strike[]{0,21,39,56,71,85,98,110,121,132,142,151,160,168,176,183,190,196,202,208,214,219,224,229,233,237,241,245,249,252,255};
inline constexpr unsigned char follow[]{0,11,22,33,43,54,64,75,85,95,105,114,124,133,142,150,159,167,175,182,189,196,203,209,215,221,226,231,236,240,244,248,252,255};
inline constexpr unsigned char black[]{
    0,0,0,1,3,7,12,18,25,34,43,54,65,77,89,101,114,127,140,152,165,177,188,199,209,218,226,234,
    240,245,250,253,254,255,255,255,255,255,253,247,237,223,206,187,166,144,121,99,78,59,42,27,15,7,2,0
};

template<std::size_t N>
float sample(const unsigned char (&track)[N],double frame) {
    const double t=std::clamp(frame,0.,double(N-1));
    const auto i=static_cast<std::size_t>(t);
    return std::lerp(float(track[i]),float(track[std::min(i+1,N-1)]),float(t-i))/255.f;
}
}
