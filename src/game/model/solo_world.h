#pragma once
#include "game/core/consts.h"
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

// The directory identifies a save, not a map. Two copies of the same
// seed can be played independently and a rename never moves a village.
struct SoloWorld {
    unsigned id=0;
    std::string name;
    std::uint32_t seed=storySeed;

    static constexpr int maxName=20;
    static std::string display(std::string_view name);
    static std::optional<std::uint32_t> parseSeed(std::string_view text);
    static std::vector<SoloWorld> list(const std::filesystem::path& root);
    static std::optional<SoloWorld> create(const std::filesystem::path& root,std::string name,std::uint32_t seed);
    bool rename(const std::filesystem::path& root,std::string name);
    std::filesystem::path folder() const;
};
