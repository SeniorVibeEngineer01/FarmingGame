#pragma once
#include "consts.h"

struct Rect {
    int x, y, w, h;
};

struct Point {
    int x, y;
};

struct Segment {
    int x0, y0, x1, y1;
};

struct Selection {
    bool active = false;
    int x = 0;
    int y = 0;
    Color selectionColor = {0, 0, 0, 0};

    std::uint32_t worldSeed=storySeed;

    // Save names encode a reversible map pin, independently of the terrain generator.
    std::uint64_t regionId() const {
        const auto c=selectionColor;
        return (std::uint64_t{c.r}<<56) | (std::uint64_t{c.g}<<48)
             | (std::uint64_t{c.b}<<40) | (std::uint64_t{c.a}<<32)
             | (static_cast<std::uint64_t>(x)<<16) | static_cast<std::uint64_t>(y);
    }
};

struct ClickEvent {
    int screenX, screenY;
    bool isTouch;
};