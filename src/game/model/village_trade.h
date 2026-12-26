#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <istream>
#include <ostream>
#include "game/model/building_levels.h"

// A contract always carries its input out and its output back along the same road.
class VillageTrade {
public:
    static constexpr int reserve = 30, capacity = 24, salePrice = 18;
    static constexpr double speed = 44, exchange = 1.4, unloading = 1.2;
    struct Contract {
        const char* destination;
        const char* goods;
        int cost, yield;
        int required, ore;
        const char* benefit;
        const char* plural=nullptr;
        const char* goodsName(int quantity) const { return plural && quantity!=1 ? plural : goods; }
    };
    static constexpr std::array<Contract,3> contracts{{
        {"MUEHLE", "KORN", 6, 4, 8, 35, "TRUPPEN 5 ERZ BILLIGER", nullptr},
        {"SAEGEWERK", "HOLZ", 2, 3, 9, 70, "BAU 10 ERZ BILLIGER", nullptr},
        {"SCHMIEDE", "WERKZEUG", 2, 1, 4, 120, "MINEN +2 ERZ UND VERKAUF", "WERKZEUGE"}
    }};
    static constexpr std::array names{"HOF","MARKT","GILDE","HANDELSSTADT"};

    struct Merchant {
        double length = 0, time = 0;
        bool enabled = true;
        int deliveries = 0, lastLoad = 0;
        int level = 1;
        double speed() const { return VillageTrade::speed*(1+0.2*(level-1)); }
        double travel() const { return length/speed(); }
        double arrival() const { return 2*travel()+exchange; }
        bool away() const { return time>0 && time<arrival(); }
        bool returning() const { return time>=travel()+exchange && away(); }
        bool atMarket() const { return time>=travel() && time<travel()+exchange && away(); }
        bool delivered() const { return time>=arrival(); }
        double distance() const {
            return std::clamp(std::min(time,arrival()-time)*speed(),0.0,length);
        }
    };

    int level() const { return tier; }
    int goods(int i) const { return stock.at(i); }
    const Merchant& merchant(int i) const { return traders.at(i); }
    int postLevel(int i) const { return postLevels.at(i); }
    int yield(int i) const { return contracts.at(i).yield+postLevel(i)-1; }
    int lastLoad(int i) const { return traders.at(i).lastLoad; }
    bool unlocked(int i) const { return i>=0 && i<tier && i<static_cast<int>(contracts.size()); }
    bool complete() const { return tier==static_cast<int>(names.size()); }

    void connect(int i, double length) {
        traders.at(i).length=std::isfinite(length) && length>=1 ? length : 0;
    }

    void setPostLevel(int i, int level) {
        if (i>=0 && i<static_cast<int>(postLevels.size()) && BuildingLevels::valid(level)) postLevels[i]=level;
    }

    void setMerchantLevel(int i, int level) {
        if (i<0 || i>=static_cast<int>(traders.size()) || level<1 || level>3) return;
        auto& m=traders[i];
        if (level==m.level) return;
        // Keep the distance on either leg, or the elapsed time at either stop.
        const auto previous=m;
        m.level=level;
        if (previous.delivered()) m.time=m.arrival()+(previous.time-previous.arrival());
        else if (previous.atMarket()) m.time=m.travel()+(previous.time-previous.travel());
        else if (previous.returning()) m.time=m.arrival()-previous.distance()/m.speed();
        else m.time=previous.distance()/m.speed();
    }

    bool toggle(int i) {
        if (!unlocked(i) || traders[i].length<=0) return false;
        traders[i].enabled=!traders[i].enabled;
        return true;
    }

    bool canUpgrade(int ore) const {
        if (complete()) return false;
        const auto& c=contracts[tier-1];
        return stock[tier-1]>=c.required && ore>=c.ore;
    }

    bool upgrade(int& ore) {
        if (!canUpgrade(ore)) return false;
        const auto& c=contracts[tier-1];
        stock[tier-1]-=c.required;
        ore-=c.ore;
        ++tier;
        if (complete()) sell(ore);
        return true;
    }

    // Keep room for a full load even with goods left over before a market upgrade.
    int storage(int i) const { return capacity+std::max(postLevel(i)-3,0); }
    bool storeWood() {
        // Leave the paid sawmill delivery room even if it is still on the road.
        const int reserved=traders[1].away() ? yield(1) : 0;
        if (stock[1]+reserved>=storage(1)) return false;
        ++stock[1];
        return true;
    }
    bool full(int i) const { return stock.at(i)+yield(i)>storage(i); }

    void write(std::ostream& out) const {
        out<<tier<<'\n';
        for (std::size_t i=0;i<traders.size();++i) {
            const auto& m=traders[i];
            out<<stock[i]<<' '<<m.enabled<<' '<<m.deliveries<<' '<<m.time<<'\n';
        }
    }

    // Lengths come from the current terrain. A paid load, including the
    // unloading interval after credit, resumes at its original time.
    bool read(std::istream& in) {
        auto saved=*this;
        if (!(in>>saved.tier) || saved.tier<1 || saved.tier>static_cast<int>(names.size())) return false;
        for (int i=0;i<static_cast<int>(traders.size());++i) {
            auto& m=saved.traders[i];
            auto& count=saved.stock[i];
            m.lastLoad=0;
            // An upgraded post may now offer more than the reserved space.
            if (!(in>>count>>m.enabled>>m.deliveries>>m.time) || count<0 || count>saved.storage(i) ||
                m.deliveries<0 || !std::isfinite(m.time) || m.time<0 || m.time>=m.arrival()+unloading ||
                (m.time && !m.length) || (m.away() && count+contracts[i].yield>saved.storage(i)) ||
                (!saved.unlocked(i) && ((count && i!=1) || m.time || m.deliveries))) return false;
        }
        *this=saved;
        return true;
    }

    void update(double dt, int& ore) {
        if (!(dt>0) || !std::isfinite(dt)) return;
        // Settle all arrivals at a common time before another trader consumes their goods.
        while (dt>0) {
            std::array<bool,3> active{};
            double step=dt;
            for (int i=0;unlocked(i);++i) {
                auto& m=traders[i];
                if (m.length==0) continue;
                if (!m.time) {
                    const auto& c=contracts[i];
                    int& input=i ? stock[i-1] : ore;
                    if (!m.enabled || full(i) || input<c.cost+(i ? 0 : reserve)) continue;
                    input-=c.cost;
                }
                const double next=m.arrival()+(m.delivered()?unloading:0);
                step=std::min(step,next-m.time);
                active[i]=true;
            }
            for (int i=0;unlocked(i);++i) {
                if (!active[i]) continue;
                active[i]=false;
                auto& m=traders[i];
                const bool unloadingNow=m.delivered();
                m.time+=step;
                if (unloadingNow) {
                    if (m.time+1e-8>=m.arrival()+unloading) m.time=0;
                } else if (m.time+1e-8>=m.arrival()) {
                    m.time=m.arrival();
                    if (m.deliveries<std::numeric_limits<int>::max()) ++m.deliveries;
                    m.lastLoad=std::min(yield(i),storage(i)-stock[i]);
                    stock[i]+=m.lastLoad;
                    if (complete()) sell(ore);
                }
            }
            dt-=step;
        }
    }

private:
    std::array<Merchant,3> traders{};
    std::array<int,3> stock{};
    std::array<int,3> postLevels{1,1,1};
    int tier=1;

    void sell(int& ore) {
        const int proceeds=stock.back()*salePrice;
        ore+=std::min(proceeds,std::numeric_limits<int>::max()-ore);
        stock.back()=0;
    }
};
