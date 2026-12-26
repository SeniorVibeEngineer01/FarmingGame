#pragma once
#include "game/i18n/language.h"

#include <cmath>
#include <optional>
#include <string>
#include "engine/ui/text.h"
#include "game/model/village_supplies.h"
#include "game/model/village_upgrades.h"
#include "game/view/strategy_atlas.h"

class VillagePanel {
public:
    using C=StrategyCampaign;
    static constexpr std::array choices{C::Mine,C::Tower,C::Wall,C::BuilderHut};
    bool menuOpen=false, building=false, touchPreview=false, trading=false;
    int following=-1;
    std::optional<C::Kind> placement;
    std::optional<VillageUpgrades::Target> upgrading;

    void close() {
        menuOpen=building=touchPreview=trading=false;
        following=-1;
        placement.reset();
        upgrading.reset();
    }

    bool buildingActive() const { return building || placement.has_value(); }

    bool active() const { return menuOpen || buildingActive() || trading || upgrading.has_value(); }

    static const char* constructionName(C::Kind kind) {
        switch (kind) {
            case C::Mine: return i18n::tr("MINE");
            case C::Wall: return i18n::tr("MAUER");
            case C::BuilderHut: return i18n::tr("BAUHUETTE");
            default: return i18n::tr("WACHTURM");
        }
    }

    struct BuildingActions {
        SDL_FRect info, upgrade;

        bool contains(SDL_FPoint p, float extraHeight=0) const {
            const SDL_FRect buttons{info.x,info.y,upgrade.x+upgrade.w-info.x,info.h+extraHeight};
            return SDL_PointInRectFloat(&p,&buttons);
        }

        void draw(SDL_Renderer* renderer, SDL_FPoint pointer, int cost, bool ready) const {
            const auto label=[&](SDL_FRect r,const std::string& value,SDL_Color color) {
                fill(renderer,r,SDL_PointInRectFloat(&pointer,&r)?SDL_Color{31,77,73,255}:SDL_Color{22,28,47,255});
                const float line=std::max(1.f,std::round(r.h/21));
                fill(renderer,{r.x,r.y+r.h-line,r.w,line},color);
                int size=std::max(1,static_cast<int>(std::round(r.h/14)));
                Text text(size,color,1,renderer);
                while (size>1 && text.measureTextWidth(value)>r.w-4) text.setScale(--size);
                text.drawText(r.x+(r.w-text.measureTextWidth(value))/2,r.y+(r.h-text.lineHeight())/2,value,false);
            };
            label(info,i18n::tr("INFO"),{250,238,208,255});
            label(upgrade,cost?i18n::tr("AUSBAU ")+std::to_string(cost):i18n::tr("MAX"),
                  ready?SDL_Color{255,202,99,255}:SDL_Color{170,184,199,255});
        }
    };

    struct Layout {
        float scale, column, row, tradeScale;
        float start, dockScale;

        static constexpr float dockWidth=334;
        SDL_FRect dock(float x=0, float w=dockWidth) const { return {start+x*dockScale,8,w*dockScale,32*dockScale}; }
        SDL_FRect stock() const { return dock(0,84); }
        SDL_FRect menu() const { return dock(88,96); }
        SDL_FRect selection() const { return dock(188,48); }
        SDL_FRect village(int i) const { return dock(240+32.f*i,30); }

        SDL_FRect entry(int i) const {
            return {start+(2+136*(i%2))*dockScale,8+(36+44*(i/2))*dockScale,132*dockScale,40*dockScale};
        }
        SDL_FRect workshop() const { return entry(0); }
        SDL_FRect build() const { return entry(1); }
        SDL_FRect levels() const { return entry(2); }
        SDL_FRect trade() const { return entry(3); }
        SDL_FRect overview() const { return entry(4); }
        SDL_FRect world() const { return entry(5); }
        SDL_FRect chronicle() const {
            auto box=entry(4);
            box.y+=box.h+4;
            box.w=world().x+world().w-box.x;
            return box;
        }

        BuildingActions actions(SDL_FRect building, int width, int height, float zoom) const {
            const float floor=menu().y+menu().h+3;
            // Follow the camera more gently than the roof. Leave room for a four-digit price.
            const float limit=std::min({3.f,(width-8)/164.f,(height-floor-2)/28.f});
            const float s=std::min(std::max(.65f,scale*std::sqrt(zoom)),std::max(0.f,limit));
            const float x=std::clamp(building.x+building.w/2-82*s,4.f,std::max(4.f,width-164*s-4));
            const float y=std::clamp(building.y-27*s,floor,std::max(floor,height-28*s-2));
            return {{x,y,53*s,28*s},{x+54*s,y,110*s,28*s}};
        }

        SDL_FRect ledger(float y, float h) const {
            return {10,option(0).y+y*tradeScale,299*tradeScale,h*tradeScale};
        }
        SDL_FRect route(int i) const { return ledger(45+i*45.f,42); }
        SDL_FRect toggle(int i) const {
            const auto card=route(i);
            return {card.x+231*tradeScale,card.y,68*tradeScale,card.h};
        }
        SDL_FRect upgrade() const { return ledger(181,44); }
        SDL_FRect option(int i) const {
            return {10+(i%2)*column,14+32*dockScale+(i/2)*row,column-3,row-3};
        }
        SDL_FRect message() const { return ledger(0,28); }

        bool overControls(SDL_FPoint p) const {
            const auto bar=dock(), notice=message();
            return SDL_PointInRectFloat(&p,&bar) || SDL_PointInRectFloat(&p,&notice);
        }
    };

    static Layout layout(int width, int height) {
        const float scale=std::clamp(std::min(width/640.f,height/460.f),1.f,2.f);
        const float dock=std::min((width-12)/Layout::dockWidth,scale);
        return {scale,std::min((width-18)/2.f,192*scale),std::min((height-18-32*dock)/2,62*scale),
                std::min({(height-20-32*dock)/225,(width-20)/299.f,scale}),(width-Layout::dockWidth*dock)*.5f,dock};
    }

    static void ore(SDL_Renderer* renderer, float x, float y, float s) {
        const auto bar=[&](int left, int top, int w, int h, SDL_Color color) {
            fill(renderer,{x+left*s,y+top*s,w*s,h*s},color);
        };
        bar(-4,-2,8,5,{66,38,38,255});
        bar(-3,-3,6,7,{100,55,34,255});
        bar(-3,-2,6,4,{220,124,39,255});
        bar(-2,-3,4,4,{255,191,68,255});
        bar(-2,-2,2,2,{255,246,177,255});
    }

    void render(SDL_Renderer* renderer, const StrategySprites::Atlas& atlas,
                const VillageSupplies& supplies, SDL_Texture* icons,
                std::size_t selected, int width, int height, const std::string& notice = {},
                const FigureAnimations::LevelSheets* traders = nullptr, SDL_FPoint pointer={-1,-1}) const {
        const auto ui=layout(width,height);
        const auto& economy=supplies.economy();
        const int font=static_cast<int>(2*ui.scale);
        const SDL_Color paper{250,238,208,255}, muted{170,184,199,255}, amber{255,202,99,255};
        const SDL_Color navy{22,28,47,247}, moss{31,77,73,253};
        Text text(font,paper,1,renderer);
        const auto box=[&](SDL_FRect r,SDL_Color color,SDL_Color edge) {
            fill(renderer,r,color);
            fill(renderer,{r.x,r.y+r.h-2*ui.scale,r.w,2*ui.scale},edge);
        };
        const auto label=[&](SDL_FRect r,const std::string& value,SDL_Color color) {
            text.setScale(font);
            for (int size=font;size>1 && text.measureTextWidth(value)>r.w-4;--size) text.setScale(size-1);
            text.setColor(color);
            text.drawText(r.x+(r.w-text.measureTextWidth(value))/2,r.y+(r.h-text.lineHeight())/2,value,false);
        };
        const auto wallet=ui.stock();
        const float s=ui.dockScale;
        fill(renderer,wallet,navy);
        ore(renderer,wallet.x+11*s,wallet.y+8*s,1.5f*s);
        label({wallet.x+20*s,wallet.y,wallet.w-20*s,16*s},std::to_string(economy.ore(0))+i18n::tr(" ERZ"),amber);
        const auto tenths=std::lround(economy.orePerSecond(0)*10);
        const auto rate=i18n::format("+{0},{1} ERZ/S",{std::to_string(tenths/10),std::to_string(tenths%10)});
        label({wallet.x,wallet.y+16*s,wallet.w,16*s},rate,tenths?SDL_Color{92,209,161,255}:muted);
        const auto icon=[&](SDL_FRect box,int index,float x) {
            const SDL_FRect src{index*16.f,0,16,16};
            const SDL_FRect dest{box.x+x*s,box.y+box.h/2-13*s,24*s,24*s};
            if (icons) SDL_RenderTexture(renderer,icons,&src,&dest);
        };
        constexpr SDL_Color flags[]{{89,215,167,255},{213,129,237,255},{247,140,75,255}};
        const auto menu=ui.menu();
        box(menu,menuOpen || SDL_PointInRectFloat(&pointer,&menu)?moss:navy,{92,209,161,255});
        label({menu.x,menu.y,menu.w-21*s,menu.h},i18n::tr("DORFMENUE"),paper);
        icon(menu,menuOpen?9:8,71);
        if (menuOpen) {
            const auto entry=[&](SDL_FRect rect,int sprite,const char* name,SDL_Color border) {
                box(rect,SDL_PointInRectFloat(&pointer,&rect)?moss:navy,border);
                icon(rect,sprite,6);
                label({rect.x+30*s,rect.y,rect.w-32*s,rect.h},name,paper);
            };
            entry(ui.workshop(),0,i18n::tr("KASERNE"),{92,209,161,255});
            entry(ui.build(),1,i18n::tr("BAUEN"),amber);
            entry(ui.levels(),2,i18n::tr("DORF"),{119,198,231,255});
            entry(ui.trade(),3,i18n::tr("HANDEL"),economy.trade().canUpgrade(economy.ore(0))?amber:muted);
            entry(ui.overview(),10,i18n::tr("UEBERSICHT"),amber);
            entry(ui.world(),11,i18n::tr("WELTKARTE"),{92,209,161,255});
        }
        constexpr const char* tips[]{"HEIMAT","MARSCHALL","BRUMMFELS"};
        for (int i=0;i<3;++i) {
            const auto rect=ui.village(i);
            const bool hover=SDL_PointInRectFloat(&pointer,&rect);
            box(rect,hover?moss:navy,flags[i]);
            icon(rect,i+4,3);
            if (hover && !active()) {
                const SDL_FRect tip{std::clamp(rect.x-26*s,2.f,width-100*s),rect.y+rect.h+2,98*s,21*s};
                fill(renderer,tip,navy);
                label(tip,i18n::tr(tips[i]),paper);
            }
        }
        const auto count=ui.selection();
        box(count,navy,selected?amber:muted);
        icon(count,7,2);
        label({count.x+25*s,count.y,22*s,count.h},std::to_string(selected),selected?amber:muted);
        if (trading) {
            const auto& trade=economy.trade();
            const auto& contracts=VillageTrade::contracts;
            const float tradeSize=ui.tradeScale;
            fill(renderer,ui.ledger(0,225),{15,20,36,255});
            const auto line=[&](SDL_FRect card,float x,float y,float w,const std::string& value,SDL_Color color) {
                label({card.x+x*tradeSize,card.y+y*tradeSize,w*tradeSize,18*tradeSize},value,color);
            };
            const auto top=ui.ledger(0,42);
            box(top,navy,flags[0]);
            line(top,0,1,132,i18n::tr(VillageTrade::names[trade.level()-1]),amber);
            line(top,132,1,167,i18n::tr("RESERVE ")+std::to_string(VillageTrade::reserve)+i18n::tr(" ERZ"),muted);
            for (int i=0;i<3;++i) {
                const auto& c=contracts[i];
                const auto& merchant=trade.merchant(i);
                const bool unlocked=trade.unlocked(i) && merchant.length>0;
                line(top,i*94.f,20,i==2?111.f:94.f,std::to_string(trade.goods(i))+" "+i18n::tr(c.goodsName(trade.goods(i))),unlocked?paper:muted);
                const auto card=ui.route(i);
                const bool focus=following==i;
                box(card,focus?moss:navy,{59,77,91,255});
                if (auto* portrait=traders?traders->get(renderer,merchant.level):nullptr)
                    FigureAnimations::drawCell(renderer,portrait,12*i+8,12,50,50,{25,47},
                        {card.x+18*tradeSize,card.y+36*tradeSize},tradeSize*32/50,SDL_FLIP_NONE,unlocked?paper:muted);
                const int amount=trade.yield(i);
                const auto title=i18n::format("{0} {1} {2}>{3} {4}",{i18n::tr(c.destination),std::to_string(c.cost),
                    i ? i18n::tr(contracts[i-1].goodsName(c.cost)) : i18n::tr("ERZ"),
                    std::to_string(amount),i18n::tr(c.goodsName(amount))});
                line(card,32,2,197,title,unlocked?paper:muted);
                std::string status;
                if (!merchant.length) status=i18n::tr("KEIN LANDWEG");
                else if (!unlocked) status=std::string(i18n::tr("AB "))+i18n::tr(VillageTrade::names[i]);
                else if (merchant.delivered()) status=i18n::tr("GELIEFERT");
                else if (merchant.away()) {
                    status=merchant.atMarket()?i18n::tr("TAUSCH"):merchant.returning()?i18n::tr("HEIMWEG"):i18n::tr("HINWEG");
                    status+="  "+std::to_string(static_cast<int>(std::ceil(merchant.arrival()-merchant.time)))+i18n::tr(" S");
                    fill(renderer,{card.x,card.y+39*tradeSize,static_cast<float>(merchant.time/merchant.arrival())*229*tradeSize,3*tradeSize},amber);
                } else if (!merchant.enabled) status=i18n::tr("PAUSIERT");
                else if (trade.full(i)) status=i18n::tr("LAGER VOLL");
                else if (!i) status=i18n::tr("START AB ")+std::to_string(VillageTrade::reserve+c.cost)+i18n::tr(" ERZ");
                else status=std::string(i18n::tr("WARTET AUF "))+i18n::tr(contracts[i-1].goods);
                line(card,32,20,197,status,unlocked?amber:muted);
                if (unlocked) {
                    box(ui.toggle(i),merchant.enabled?moss:navy,flags[0]);
                    label(ui.toggle(i),merchant.enabled?i18n::tr("PAUSE"):i18n::tr("START"),paper);
                } else label(ui.toggle(i),i18n::tr("STUFE ")+std::to_string(i+1),muted);
            }
            const auto next=ui.upgrade();
            if (trade.complete()) {
                box(next,moss,amber);
                line(next,0,2,299,i18n::tr("HANDELSSTADT   +2 ERZ JE MINE"),amber);
                line(next,0,21,299,i18n::tr("VERKAUF   1 WERKZEUG > ")+std::to_string(VillageTrade::salePrice)+i18n::tr(" ERZ"),paper);
            } else {
                const auto& c=contracts[trade.level()-1];
                const bool ready=trade.canUpgrade(economy.ore(0));
                box(next,ready?moss:navy,ready?amber:muted);
                line(next,0,2,299,std::string(i18n::tr("AUSBAU "))+(trade.level()==3?i18n::tr("STADT"):i18n::tr(VillageTrade::names[trade.level()]))+"  "+
                     std::to_string(c.required)+" "+i18n::tr(c.goodsName(c.required))+" + "+std::to_string(c.ore)+i18n::tr(" ERZ"),ready?amber:paper);
                line(next,0,21,299,i18n::tr(c.benefit),ready?paper:muted);
            }
            return;
        }
        if (building) {
            for (std::size_t i=0;i<choices.size();++i) {
                const auto kind=choices[i];
                const auto card=ui.option(static_cast<int>(i));
                const int price=economy.constructionPrice(kind);
                const bool ready=economy.ore(0)>=price;
                box(card,ready?moss:navy,ready?amber:muted);
                C::Entity sprite;
                sprite.kind=kind;
                const auto bounds=atlas.spriteBounds(kind,false,{0,0},1);
                const float size=(card.h-10)/std::max(bounds.w,bounds.h);
                atlas.draw(renderer,sprite,{card.x+card.h/2,card.y+card.h-6},size);
                const float w=card.w-card.h;
                label({card.x+card.h,card.y,w,card.h/2},constructionName(kind),paper);
                label({card.x+card.h,card.y+card.h/2,w,card.h/2},std::to_string(price)+i18n::tr(" ERZ"),
                      ready?amber:SDL_Color{255,163,126,255});
            }
        }
        if (placement) {
            box(ui.message(),navy,notice.empty()?flags[0]:flags[2]);
            const auto price=std::to_string(economy.constructionPrice(*placement));
            const auto action=touchPreview?i18n::tr(" ERZ   NOCHMAL TIPPEN"):i18n::tr(" ERZ   PLATZ WAEHLEN");
            label(ui.message(),notice.empty()?std::string(constructionName(*placement))+" "+price+action:notice,
                  notice.empty()?paper:amber);
        }
    }

private:
    static void fill(SDL_Renderer* renderer, SDL_FRect r, SDL_Color color) {
        if (r.w<=0 || r.h<=0) return;
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
        SDL_RenderFillRect(renderer,&r);
    }
};
