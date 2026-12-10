#pragma once

#include "../studio/studio.hpp"

namespace reif::net {
struct Level {
    explicit Level(const studio::fs::path& file);

    studio::Vec point(const studio::Json& coordinates) const;
    studio::Vec move(studio::Vec from, studio::Vec displacement, int baseLevel) const;
    bool reachable(studio::Vec from, studio::Vec to, float distance, int baseLevel) const;
    studio::Collider baseWall() const;

    studio::Document scene;
    std::string fingerprint;
    studio::Json survival;
    std::array<studio::Vec, 2> spawns;
    studio::Vec loot, base;
    int respawnMs;
private:
    std::vector<studio::Collider> solids;
    std::vector<studio::Collider> fortified;
};

studio::Json coordinates(studio::Vec value);
}
