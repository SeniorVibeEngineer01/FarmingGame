#include "solo_world.h"
#include <algorithm>
#include <charconv>
#include <fstream>

namespace fs=std::filesystem;
namespace {
std::string trim(std::string name) {
    const auto start=name.find_first_not_of(' ');
    return start==name.npos ? "" : name.substr(start,name.find_last_not_of(' ')-start+1);
}

bool valid(const std::string& name) {
    const auto label=SoloWorld::display(name);
    return !label.empty() && label.size()<=SoloWorld::maxName && trim(name)==name;
}

bool store(const fs::path& dir,const SoloWorld& world) {
    const auto file=dir/"world.txt";
    const auto pending=dir/"world.tmp";
    std::ofstream out(pending);
    out<<"WORLD1 "<<world.seed<<'\n'<<world.name<<'\n';
    out.close();
    if (!out) return false;
    std::error_code error;
    fs::rename(pending,file,error);
    return !error;
}

bool hasVillages(const fs::path& directory) {
    std::error_code error;
    for (fs::directory_iterator it(directory,error),end; !error && it!=end; it.increment(error)) {
        const auto file=it->path().filename().u8string();
        if (file.starts_with(u8"village-") && file.ends_with(u8".sav")) return true;
    }
    return false;
}
}

// The game's bitmap font has ASCII glyphs. Preserve the UTF-8 name on disk.
std::string SoloWorld::display(std::string_view name) {
    std::string label;
    for (size_t i=0;i<name.size();++i) {
        const auto c=static_cast<unsigned char>(name[i]);
        if (c>=32 && c<127) label+=char(c);
        else if (c==0xc3 && ++i<name.size()) {
            switch (static_cast<unsigned char>(name[i])) {
            case 0x84: case 0xa4: label+="AE"; break;
            case 0x96: case 0xb6: label+="OE"; break;
            case 0x9c: case 0xbc: label+="UE"; break;
            case 0x9f: label+="SS"; break;
            default: return {};
            }
        } else return {};
    }
    return label;
}

std::optional<std::uint32_t> SoloWorld::parseSeed(std::string_view text) {
    if (text.empty()) return {};
    std::uint32_t value;
    const auto end=text.data()+text.size();
    const auto result=std::from_chars(text.data(),end,value);
    if (result.ec!=std::errc{} || result.ptr!=end) return {};
    return value;
}

fs::path SoloWorld::folder() const {
    return id ? fs::path("worlds")/std::to_string(id) : fs::path{};
}

std::vector<SoloWorld> SoloWorld::list(const fs::path& root) {
    std::vector<SoloWorld> worlds;
    if (root.empty()) return worlds;
    std::error_code error;
    for (fs::directory_iterator it(root/"worlds",error),end; !error && it!=end; it.increment(error)) {
        const auto file=it->path().filename().u8string();
        const auto id=parseSeed(std::string(file.begin(),file.end()));
        if (!id || !*id || file.size()!=std::to_string(*id).size()) continue;
        std::error_code ec;
        if (!fs::is_directory(it->symlink_status(ec))) continue;
        std::ifstream in(it->path()/"world.txt");
        std::string header,name;
        if (!std::getline(in,header) || !header.starts_with("WORLD1 ") ||
            !std::getline(in,name) || !valid(name)) continue;
        const auto seed=parseSeed(std::string_view(header).substr(7));
        if (seed) worlds.push_back({*id,name,*seed});
    }
    std::sort(worlds.begin(),worlds.end(),[](const auto& a,const auto& b){return a.id>b.id;});
    // The original shared map remains playable with or without the story tracker.
    if (hasVillages(root) || hasVillages(root/"story")) worlds.push_back({0,"Morgenhain",storySeed});
    return worlds;
}

std::optional<SoloWorld> SoloWorld::create(const fs::path& root,std::string name,std::uint32_t seed) {
    name=trim(name);
    if (root.empty() || !valid(name)) return {};
    std::error_code error;
    fs::create_directories(root/"worlds",error);
    if (error) return {};
    const auto existing=list(root);
    SoloWorld world{existing.empty()?1u:existing.front().id+1,name,seed};
    while (world.id) {
        const auto dir=root/world.folder();
        if (fs::create_directory(dir,error)) {
            if (store(dir,world)) return world;
            return {};
        }
        if (error) return {};
        ++world.id;
    }
    return {};
}

bool SoloWorld::rename(const fs::path& root,std::string next) {
    next=trim(next);
    if (!id || root.empty() || !valid(next) || !store(root/folder(),{id,next,seed})) return false;
    name=next;
    return true;
}
