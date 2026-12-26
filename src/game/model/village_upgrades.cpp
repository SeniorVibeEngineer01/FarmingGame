#include "village_upgrades.h"
#include "game/i18n/language.h"

namespace {
constexpr int heroPrice=55, guardPrice=30;
constexpr std::array buildingPrice{60,45,35,40,30};
constexpr std::array buildingNames{"RATHAUS","KASERNE","MINE","WACHTURM","ERZLAGER"};
}

const SkeletonEncounter::Fighter* VillageUpgrades::defence(int slot) const {
    if (slot<0 || slot>=count(Village)) return nullptr;
    const auto& site=sites[slot];
    if (site.kind==C::Hall && battle.hall().isBuilding()) return &battle.hall();
    if (site.kind==C::Wall) return &battle.wall(site.number);
    if (site.kind==C::Tower) return &battle.friendlyTower(site.number);
    return nullptr;
}

std::pair<int,int> VillageUpgrades::health(Target t) const {
    if (t.slot<0 || t.slot>=count(t.tab)) return {};
    if (t.tab==Squad) {
        if (!t.slot) return {battle.remainingPlayerHealth(),battle.playerHealthLimit()};
        const auto& unit=allies[t.slot-1];
        return {unit.health,unit.maxHealth};
    }
    if (t.tab!=Village) return {};
    if (const auto* building=defence(t.slot)) return {building->health,building->maxHealth()};
    const int capacity=SkeletonEncounter::Fighter::structureHealth(kind(t.slot),level(t));
    return {capacity,capacity};
}

int VillageUpgrades::level(Target t) const {
    const int i=t.slot;
    if (i<0 || i>=count(t.tab)) return 0;
    if (t.tab==Squad) return i ? allies[i-1].level : battle.playerLevel();
    if (t.tab==Trade) return i%2 ? stocks.trade().merchant(i/2).level : stocks.trade().postLevel(i/2);
    const auto site=sites[i];
    switch (site.kind) {
        case C::Depot:
        case C::BuilderHut: return site.localLevel;
        case C::Hall: return stocks.hallLevel(0);
        case C::Workshop: return stocks.workshopLevel(0);
        case C::Wall: return battle.wall(site.number).level;
        case C::Mine: return stocks.mineLevel(stocks.mineLine(0,site.number));
        default: return battle.friendlyTowerLevel(site.number);
    }
}

int VillageUpgrades::price(Target t) const {
    const int rank=level(t);
    if (!rank || rank>=maximum(t)) return 0;
    if (t.tab==Squad) return rank*(t.slot ? guardPrice : heroPrice);
    if (t.tab==Trade) return rank*(t.slot%2 ? 25 : 40);
    if (kind(t.slot)==C::BuilderHut) return rank*25;
    return rank*(kind(t.slot)==C::Wall ? 8 : buildingPrice[kind(t.slot)]);
}

std::string VillageUpgrades::name(Target t) const {
    const int i=t.slot;
    if (t.tab==Squad) return i ? i18n::tr(VillageRoster::home[i-1].name) : i18n::tr("BLUMENHELD");
    if (t.tab==Trade) {
        constexpr std::array names{"KORNHAENDLER","HOLZHAENDLER","WERKZEUGHAENDLER"};
        return i%2 ? i18n::tr(names[i/2]) : i18n::tr(VillageTrade::contracts[i/2].destination);
    }
    const auto site=sites[i];
    if (site.kind==C::BuilderHut) return i18n::tr("BAUHUETTE ")+std::to_string(site.number+1);
    if (site.kind==C::Wall) return i18n::tr("MAUER ")+std::to_string(site.number+1);
    std::string label=i18n::tr(buildingNames[site.kind]);
    if (site.kind==C::Mine || site.kind==C::Tower) label+=" "+std::to_string(1+site.number);
    return label;
}

std::string VillageUpgrades::effect(Target t) const {
    const int i=t.slot, rank=level(t);
    // Show actual totals including trade discounts and hall bonuses.
    const auto change=[&](int value,int delta) {
        return std::to_string(value)+(rank>=maximum(t) || delta==0 ? "" : " > "+std::to_string(value+delta));
    };
    const auto progression=[&](auto value) {
        return change(value(rank),value(rank+1)-value(rank));
    };
    if (t.tab==Squad) {
        const int life=i ? allies[i-1].maxHealth : battle.playerHealthLimit();
        return change(life,2)+i18n::tr(" LP   ")+change(rank,1)+i18n::tr(" SCHADEN   ")+
               progression(BuildingLevels::towerProtection)+i18n::tr(" TURMSCHUTZ");
    }
    if (t.tab==Trade) {
        if (i%2) return change(100+(rank-1)*20,20)+i18n::tr("% REISETEMPO");
        const int load=stocks.trade().yield(i/2);
        return change(load,1)+" "+i18n::tr(VillageTrade::contracts[i/2].goodsName(load+1))+i18n::tr(" JE FAHRT");
    }
    const auto site=sites[i];
    switch (site.kind) {
        case C::BuilderHut: return change(100+10*(rank-1),10)+i18n::tr("% REPARATURTEMPO");
        case C::Hall: return "+"+change(rank-1,1)+i18n::tr(" ERZ FUER ALLE MINEN");
        case C::Depot: return progression([](int v){return SkeletonEncounter::Fighter::structureHealth(C::Depot,v);})+i18n::tr(" LP   ERZANNAHME");
        case C::Workshop: return progression(BuildingLevels::discount)+i18n::tr(" ERZ RABATT AUF ERSATZ");
        case C::Wall: return change(battle.wall(site.number).maxHealth(),4)+i18n::tr(" LP");
        case C::Mine: return change(stocks.deliveryYield(stocks.mineLine(0,site.number)),2)+i18n::tr(" ERZ JE LADUNG");
        default: return i18n::tr("MAX. ")+progression(BuildingLevels::damage)+i18n::tr(" SCHADEN   ")+
                        progression(BuildingLevels::cooldownMs)+i18n::tr(" MS");
    }
}

std::string VillageUpgrades::blocked(Target t) const {
    const int rank=level(t);
    if (!rank) return i18n::tr("NICHT VERFUEGBAR");
    if (rank>=maximum(t)) return i18n::tr("HOECHSTSTUFE");
    if (t.tab==Squad && t.slot && allies[t.slot-1].health<=0) return i18n::tr("ERST IN KASERNE ERSETZEN");
    if (t.tab==Trade) {
        const auto& trade=stocks.trade();
        if (!trade.merchant(t.slot/2).length) return i18n::tr("KEIN LANDWEG");
        if (!trade.unlocked(t.slot/2)) return std::string(i18n::tr("AB "))+i18n::tr(VillageTrade::names[t.slot/2])+i18n::tr(" IM HANDEL");
    }
    if (t.tab==Village && kind(t.slot)==C::Tower && !health(t).first) return i18n::tr("ERST REPARIEREN");
    if (t.tab==Village && kind(t.slot)==C::Mine && stocks.trackProgress(stocks.mineLine(0,sites[t.slot].number))<1)
        return i18n::tr("GLEIS NOCH IM BAU");
    return {};
}

bool VillageUpgrades::buy(Target t) {
    if (!blocked(t).empty() || !stocks.payForUpgrade(0,price(t))) return false;
    apply(t,level(t)+1);
    return true;
}

void VillageUpgrades::applyBuilding(int base, C::Kind kind, int number, int next) {
    if (kind==C::Hall) {
        stocks.setHallLevel(base,next);
        if (base==0) battle.setHallLevel(next);
    }
    if (kind==C::Workshop) stocks.setWorkshopLevel(base,next);
    if (kind==C::Mine) stocks.setMineLevel(stocks.mineLine(base,number),next);
}

void VillageUpgrades::apply(Target t, int next) {
    const int i=t.slot;
    if (t.tab==Squad) {
        if (i) allies[i-1].setLevel(next);
        else battle.setPlayerLevel(next);
    } else if (t.tab==Trade) {
        if (i%2) stocks.setMerchantLevel(i/2,next);
        else stocks.setPostLevel(i/2,next);
    } else {
        const auto site=sites[i];
        if (site.kind==C::Tower) battle.setFriendlyTowerLevel(site.number,next);
        else if (site.kind==C::BuilderHut || site.kind==C::Depot) sites[i].localLevel=next;
        else if (site.kind==C::Wall) battle.setWallLevel(site.number,next);
        else applyBuilding(0,site.kind,site.number,next);
    }
}

void VillageUpgrades::applyRival(std::size_t index, int next) {
    const auto& foe=battle.fighters()[index];
    battle.setFighterLevel(index,next);
    if (!foe.isBuilding()) return;
    int number=0;
    if (foe.kind==C::Mine) {
        const auto first=battle.fighters().begin();
        number=static_cast<int>(std::count_if(first,first+index,[&](const auto& other) {
            return other.base==foe.base && other.kind==C::Mine;
        }));
    }
    applyBuilding(foe.base,foe.kind,number,next);
}

void VillageUpgrades::updateRivals(float elapsed) {
    rivalClock+=elapsed;
    if (rivalClock<35) return;
    rivalClock=0;
    // Keep the original training-based progression. Higher buildings also
    // let rivals invest in the same kind of site without raising troop levels.
    int trained=battle.playerLevel();
    for (const auto& unit : allies) trained=std::max(trained,unit.level);
    std::array<int,foundingSites> limits;
    limits.fill(trained);
    for (int i=0;i<count(Village);++i)
        if (kind(i)<=C::Depot) limits[kind(i)]=std::max(limits[kind(i)],level({Village,i}));
    const auto& foes=battle.fighters();
    for (int base : {1,2}) {
        int lowest=BuildingLevels::maximum;
        std::size_t chosen=foes.size();
        for (std::size_t i=0;i<foes.size();++i) {
            const auto& foe=foes[i];
            const int limit=foe.isBuilding() ? limits[foe.kind] : trained;
            if (foe.base==base && foe.health>0 && foe.level<limit && foe.level<lowest) {
                chosen=i;
                lowest=foe.level;
            }
        }
        if (chosen==foes.size()) continue;
        const auto& foe=foes[chosen];
        const int cost=lowest*(foe.isBuilding()?buildingPrice[foe.kind]:
            (foe.isGolem() || foe.kind==C::DarkMarshal) ? heroPrice : guardPrice);
        if (stocks.ore(base)>=cost+guardPrice && stocks.payForUpgrade(base,cost)) applyRival(chosen,lowest+1);
    }
}

void VillageUpgrades::write(std::ostream& out) const {
    for (auto tab : {Squad,Village,Trade}) {
        out<<count(tab);
        for (int i=0;i<count(tab);++i) out<<' '<<level({tab,i});
        out<<'\n';
    }
    out<<battle.fighters().size();
    for (const auto& foe : battle.fighters()) out<<' '<<foe.level;
    out<<'\n';
}

bool VillageUpgrades::read(std::istream& in, std::span<const float> lengths, std::span<const IsoBases::Placement> extra, bool legacy) {
    std::size_t rivals=0;
    std::vector<int> owners;
    for (const auto& site:extra) {
        if (site.enemy) ++rivals;
        if (site.kind==C::Mine) owners.push_back(site.base);
    }
    if (owners.size()!=lengths.size() || (legacy && rivals)) return false;
    const auto foes=battle.fighters().size();
    std::array<std::vector<int>,4> ranks;
    const auto readRow=[&](int row, std::size_t expected) {
        std::size_t n;
        if (!(in>>n) || n!=expected) return false;
        ranks[row].resize(n);
        for (std::size_t i=0;i<n;++i) {
            const int limit=row==3 ? (i>=foes || battle.fighters()[i].isBuilding()?BuildingLevels::maximum:3)
                                   : maximum({static_cast<Tab>(row),static_cast<int>(i)});
            int& v=ranks[row][i];
            if (!(in>>v) || v<1 || v>limit) return false;
        }
        return true;
    };
    if (legacy && foes<2) return false;
    if (!readRow(Squad,count(Squad)) || !readRow(Village,sites.size()+extra.size()-rivals-(legacy?1:0)) ||
        !readRow(Trade,count(Trade)) || !readRow(3,foes+rivals-(legacy?2:0))) return false;
    if (legacy) {
        ranks[Village].insert(ranks[Village].begin()+C::Depot,1);
        ranks[3].resize(foes,1);
    }

    // Travel times in the save already refer to the upgraded speeds. Validate
    // the whole ledger on a copy before touching the live battle or treasury.
    auto saved=stocks;
    for (int i=0;i<count(Trade)/2;++i) {
        saved.setPostLevel(i,ranks[Trade][i*2]);
        saved.setMerchantLevel(i,ranks[Trade][i*2+1]);
    }
    if (!saved.readHome(in,lengths,owners)) return false;
    for (int i=0;i<count(Trade);++i)
        if (ranks[Trade][i]>1 && (!saved.trade().unlocked(i/2) || !saved.trade().merchant(i/2).length)) return false;
    stocks=std::move(saved);
    for (const auto& site : extra) addSite(site);
    for (int i=0;i<count(Squad);++i) apply({Squad,i},ranks[Squad][i]);
    for (int i=0;i<count(Village);++i) apply({Village,i},ranks[Village][i]);
    for (std::size_t i=0;i<battle.fighters().size();++i) applyRival(i,ranks[3][i]);
    return true;
}
