#pragma once

#include "game/view/village_panel.h"
#include "game/view/mine_rail.h"

struct UpgradeMenu {
    using U=VillageUpgrades;
    static constexpr int pageSize=8;
    float x,y,s,widthScale;
    float previewHeight=53;
    static constexpr float row=55;
    int rows,pages;

    UpgradeMenu(int width, int height, int count) {
        const auto hud=VillagePanel::layout(width,height);
        rows=std::min(pageSize/2,(count+1)/2);
        pages=(count+pageSize-1)/pageSize;
        x=10;
        y=hud.option(0).y;
        // The map and world controls stack at the bottom right on narrow screens.
        const float bottom=width<490 ? 116.f : 10.f;
        // Keep enough room for names when only the vertical space is tight.
        widthScale=std::max(0.1f,std::min(hud.scale,(width-20)/350.f));
        s=std::max(0.1f,std::min(widthScale,(height-y-bottom)/totalHeight()));
        // Use spare height for the three stages without shrinking the buttons on short screens.
        previewHeight+=std::clamp((height-y-bottom)/s-totalHeight(),0.f,22.f);
    }

    float totalHeight() const { return 36+rows*row+(pages>1?33:0)+96.f+previewHeight; }
    SDL_FRect rect(float left,float top,float w,float h) const { return {x+left*widthScale,y+top*s,w*widthScale,h*s}; }
    SDL_FRect bounds() const { return rect(0,0,350,totalHeight()); }
    SDL_FRect tab(int i) const { return rect(2+i*105.f,2,103,30); }
    SDL_FRect close() const { return rect(317,2,31,30); }
    SDL_FRect item(int i) const { return rect(3+(i%2)*173.f,36+(i/2)*row,171,row-2); }
    SDL_FRect arrow(int i) const { return rect(3+i*279.f,36+rows*row,65,30); }
    SDL_FRect buy() const { return rect(4,totalHeight()-38,342,34); }

    void draw(SDL_Renderer* renderer, const U& levels, U::Target focus, const VillageEconomy& economy,
              const StrategySprites::Atlas& atlas, const FigureAnimations::LevelSheets& friends,
              const FigureAnimations::LevelSheets& traders, const MineRail::CartSheets& carts) const;
};
