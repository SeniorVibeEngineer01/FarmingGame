#pragma once

#include <cmath>
#include "game/model/building_levels.h"
#include "game/view/strategy_sprites.h"

namespace VillageLevelsArt {

inline int frame(double seconds) { return static_cast<int>(seconds/0.16)%8; }

// Each direction has eight flutter poses. The eight intermediate poses
// collapse the fabric around the mast and unfold it on the opposite side.
inline int flagFrame(double seconds) {
    const int tick=static_cast<int>(std::fmod(seconds,60.0)/.16);
    bool west=false;
    for (const int change : {48,153,215,323}) {
        if (tick<change) break;
        const int phase=tick-change;
        if (phase<8) return west ? 15-phase : 8+phase;
        west=!west;
    }
    return (west ? 16 : 0)+frame(seconds);
}

// The wind atlas shares identical roof strips across adjacent levels.
inline constexpr SDL_Rect hallFlag(int level,bool enemy,int pose) {
    constexpr int roofs[]{0,1,1,1,2,2,3,3,3,4,4,4,5,5,6,7,7,8,9,10};
    return {102*(pose%8),638*(pose/8)+22*(roofs[level-1]+11*enemy),102,22};
}

// Each animation page has one row per level, village first and rival second.
// Each 174 x 156 frame contains the hall and tower above the workshop and mine.
inline constexpr SDL_FRect cells[]{{0,0,102,91},{0,92,76,63},{78,92,69,54},{104,0,68,87}};

inline SDL_FRect source(StrategyCampaign::Kind kind, bool enemy, int level) {
    if (kind<StrategyCampaign::Hall || kind>StrategyCampaign::Tower) return {};
    auto cell=cells[kind];
    cell.x+=174.f*enemy;
    cell.y+=156.f*(BuildingLevels::valid(level) ? level-1 : 0);
    return cell;
}

}
