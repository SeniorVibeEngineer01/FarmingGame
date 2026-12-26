#include "upgrade_menu.h"
#include "game/i18n/language.h"

void UpgradeMenu::draw(SDL_Renderer* renderer, const U& levels, U::Target focus, const VillageEconomy& economy,
                       const StrategySprites::Atlas& atlas, const FigureAnimations::LevelSheets& friends,
                       const FigureAnimations::LevelSheets& traders, const MineRail::CartSheets& carts) const {
    constexpr SDL_Color paper{250,238,208,255}, muted{170,184,199,255}, amber{255,202,99,255};
    constexpr SDL_Color ink{14,19,34,255}, navy{28,36,55,255}, moss{31,77,73,255};
    constexpr SDL_Color mint{107,227,178,255}, slate{66,83,101,255};
    const auto fill=[&](SDL_FRect box,SDL_Color color) {
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_RenderFillRect(renderer,&box);
    };
    Text text(2,paper,1,renderer);
    const auto label=[&](SDL_FRect box,const std::string& value,SDL_Color color,bool left=false) {
        int size=std::max(2,static_cast<int>(2*s+0.25f));
        text.setScale(size);
        while (size>1 && (text.measureTextWidth(value)>box.w-3 || text.lineHeight()>box.h-1)) text.setScale(--size);
        text.setColor(color);
        text.drawText(box.x+(left?0:(box.w-text.measureTextWidth(value))/2),
                      box.y+(box.h-text.lineHeight())/2,value,false);
    };
    fill(bounds(),ink);
    const auto ore=economy.ore(0);
    constexpr std::array tabs{"KASERNE","DORF","HANDEL"};
    fill(close(),navy);
    label(close(),"X",paper);
    for (int i=0;i<3;++i) {
        const auto box=tab(i);
        fill(box,focus.tab==i?moss:navy);
        if (focus.tab==i) fill({box.x,box.y+box.h-2*s,box.w,2*s},mint);
        label(box,i18n::tr(tabs[i]),paper);
    }
    const auto portrait=[&](U::Target t,int rank,SDL_FPoint center,bool preview=false) {
        const int i=t.slot;
        const float scale=preview ? 1.26f*s : s;
        SDL_FPoint foot{center.x,center.y+(preview?20.5f:17.f)*s};
        // Fit both dimensions. The wall and trade posts extend below their ground anchor.
        const auto fit=[&](SDL_FRect bounds,bool withCart=false) {
            const float width=preview ? (withCart?48:78)*widthScale : 40*s;
            const float height=(preview?previewHeight-6:42)*s;
            const float zoom=std::min(width/bounds.w,height/bounds.h);
            foot.y=center.y-(bounds.y+bounds.h/2)*zoom;
            return zoom;
        };
        if (t.tab==U::Trade) {
            if (i%2==0) {
                const float zoom=fit({-16,-30,32,32});
                atlas.drawPost(renderer,i/2,rank,foot,zoom);
            } else if (auto* art=traders.get(renderer,rank))
                FigureAnimations::drawCell(renderer,art,12*(i/2)+8,12,50,50,{25,47},foot,scale*1.22f*32/50,SDL_FLIP_NONE);
        } else if (t.tab==U::Squad && (!i || !StrategyCampaign::flying(VillageRoster::home[i-1].kind))) {
            if (auto* art=friends.get(renderer,rank))
                SpriteSequence::draw(renderer,art,SpriteSequence::friendPose(0,i),foot,scale*(i?1/1.14f:1.13f/1.4f),SDL_FLIP_HORIZONTAL);
        } else {
            StrategyCampaign::Entity sprite;
            sprite.kind=t.tab==U::Village?levels.kind(i):VillageRoster::home[i-1].kind;
            const auto shape=atlas.spriteBounds(sprite.kind,false,{},1);
            const float size=t.tab==U::Village ? fit(shape,sprite.kind==StrategyCampaign::Mine)
                                               : 37*scale/std::max(shape.w,shape.h);
            StrategySprites::UnitMotion appearance;
            appearance.level=rank;
            appearance.clip=StrategyCampaign::flying(sprite.kind)?StrategySprites::UnitClip::Walk:StrategySprites::UnitClip::Idle;
            // The hut's separate smoke plume reaches above its sprite.
            const bool hut=sprite.kind==StrategyCampaign::BuilderHut;
            SDL_Rect previous{};
            const bool clipped=hut && SDL_RenderClipEnabled(renderer);
            if (hut) {
                const float half=(preview?previewHeight:52)*s/2;
                SDL_Rect clip{int(center.x-45*s),int(center.y-half),int(90*s),int(2*half)};
                if (clipped) {
                    SDL_GetRenderClipRect(renderer,&previous);
                    SDL_GetRectIntersection(&previous,&clip,&clip);
                }
                SDL_SetRenderClipRect(renderer,&clip);
            }
            atlas.draw(renderer,sprite,foot,size,{255,255,255,255},appearance);
            if (hut) SDL_SetRenderClipRect(renderer,clipped?&previous:nullptr);
        }
    };
    const int page=focus.slot/pageSize;
    for (int n=0;n<pageSize;++n) {
        const int i=page*pageSize+n;
        if (i>=levels.count(focus.tab)) break;
        const U::Target t{focus.tab,i};
        const bool current=t==focus;
        const int rank=levels.level(t);
        const auto box=item(n);
        fill(box,current?moss:navy);
        if (current) fill({box.x,box.y,3*s,box.h},amber);
        portrait(t,rank,{box.x+23*s,box.y+26*s});
        const float tx=box.x+46*s;
        label({tx,box.y+1*s,box.w-48*s,16*s},levels.name(t),current?amber:paper,true);
        const auto [hp,capacity]=levels.health(t);
        const bool fallen=t.tab==U::Squad && i && hp<=0;
        const int limit=U::maximum(t);
        const auto cost=fallen?economy.recruitPrice(0,VillageRoster::home[i-1].kind):levels.price(t);
        const bool canReplace=fallen && economy.canRecruit(0,VillageRoster::home[i-1].kind);
        const float space=box.w-92*s;
        if (capacity>0) {
            const SDL_Color life=hp*3<capacity?SDL_Color{255,142,107,255}:mint;
            fill({tx,box.y+22*s,37*s,5*s},slate);
            fill({tx,box.y+22*s,37*s*std::clamp(hp,0,capacity)/capacity,5*s},life);
            const auto health=std::to_string(hp)+"/"+std::to_string(capacity)+i18n::tr(" LP");
            label({tx+44*s,box.y+17*s,space,16*s},fallen?i18n::tr("GEFALLEN"):health,life,true);
        }
        const float line=box.y+(capacity?33:22)*s;
        label({tx,line,42*s,17*s},std::to_string(rank)+"/"+std::to_string(limit),rank==limit?amber:muted,true);
        const bool locked=!levels.blocked(t).empty();
        const auto value=fallen?i18n::tr("ERSATZ"):rank==limit?i18n::tr("MAX"):locked?i18n::tr("GESPERRT"):std::to_string(cost)+i18n::tr(" ERZ");
        const bool ready=fallen?canReplace:!locked && ore>=cost;
        label({tx+44*s,line,space,17*s},value,canReplace?amber:ready?mint:muted,true);
        if (canReplace) fill({box.x,box.y+box.h-2*s,box.w,2*s},amber);
    }
    if (pages>1) {
        for (int i=0;i<2;++i) {
            fill(arrow(i),navy);
            label(arrow(i),i?">":"<",paper);
        }
        label(rect(70,36+rows*row,210,30),std::to_string(page+1)+" / "+std::to_string(pages),muted);
    }
    const float top=totalHeight()-91;
    const auto rank=levels.level(focus);
    const int limit=U::maximum(focus);
    const int first=std::clamp(rank-1,1,limit-2);
    for (int stage=first;stage<first+3;++stage) {
        const float left=3+(stage-first)*115.f;
        const auto box=rect(left,top-2-previewHeight,113,previewHeight);
        fill(box,stage==rank?moss:navy);
        label(rect(left+3,top-2-previewHeight,24,previewHeight),std::to_string(stage),stage==rank?amber:muted);
        const float centerY=box.y+box.h/2;
        if (focus.tab==U::Village && levels.kind(focus.slot)==StrategyCampaign::Mine) {
            portrait(focus,stage,{box.x+52*widthScale,centerY},true);
            // Loaded broadside view with the same wheelbase and gauge as the track.
            constexpr MineRail::CartPose loaded{{},0,96,{128,128},{{{-6,-3},{-6,3},{6,-3},{6,3}}}};
            loaded.draw(renderer,carts.get(renderer,stage),{s*1.24f,box.x+94*widthScale,centerY+14*s});
        } else portrait(focus,stage,{box.x+69*widthScale,centerY},true);
    }
    const auto [hp,capacity]=levels.health(focus);
    const auto health=capacity?"   "+std::to_string(hp)+"/"+std::to_string(capacity)+i18n::tr(" LP"):"";
    label(rect(4,top+3,342,21),levels.name(focus)+i18n::tr("   STUFE ")+std::to_string(rank)+"/"+std::to_string(limit)+health,amber);
    const bool hut=focus.tab==U::Village && levels.kind(focus.slot)==StrategyCampaign::BuilderHut;
    const bool damaged=focus.tab==U::Village && hp<capacity;
    if (hut || damaged) {
        label(rect(4,top+21,342,14),hut?i18n::tr("ARBEITER ANKLICKEN, DANN ZIEL"):i18n::tr("BAUARBEITER ZUM REPARIEREN SCHICKEN"),mint);
        label(rect(4,top+35,342,14),levels.effect(focus),paper);
    } else label(rect(4,top+24,342,22),levels.effect(focus),paper);
    const bool fallen=focus.tab==U::Squad && focus.slot && hp<=0;
    const auto status=fallen?std::string{}:levels.blocked(focus);
    const int cost=fallen?economy.recruitPrice(0,VillageRoster::home[focus.slot-1].kind):levels.price(focus);
    const bool ready=fallen?economy.canRecruit(0,VillageRoster::home[focus.slot-1].kind):status.empty() && ore>=cost;
    const auto button=buy();
    fill(button,ready?moss:navy);
    const SDL_Color accent=rank==limit && !fallen?amber:ready?mint:muted;
    fill({button.x,button.y+button.h-2*s,button.w,2*s},accent);
    const auto action=!status.empty()?status:ready?
        (fallen?i18n::tr("ERSETZEN   "):i18n::tr("AUFWERTEN   "))+std::to_string(cost)+i18n::tr(" ERZ"):
        ore<cost?i18n::tr("NOCH ")+std::to_string(cost-ore)+i18n::tr(" ERZ"):i18n::tr("ERSATZ GESPERRT");
    label(button,action,ready?paper:accent);
}
