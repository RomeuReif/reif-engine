#pragma once

#include "../world/environment.hpp"

namespace reif::net {
struct Level {
    explicit Level(const studio::fs::path& file);

    studio::Vec point(const studio::Json& coordinates) const;
    studio::Vec move(studio::Vec from, studio::Vec displacement, int baseLevel, bool gateClosed=false) const;
    bool reachable(studio::Vec from, studio::Vec to, float distance, int baseLevel, bool gateClosed=false) const;
    studio::Collider baseWall() const;
    studio::Collider questGate() const;
    studio::Json streaming() const;

    studio::Document scene;
    std::string fingerprint;
    studio::Json survival, quest;
    bool studioGameplay=false;
    std::array<studio::Vec, 2> spawns;
    studio::Vec loot, base;
    int respawnMs;
private:
    struct HeightTile {
        std::vector<float> heights;
        std::uint64_t lastUse;
    };
    std::optional<ri::CellStream> cells_;
    std::map<ri::CellCoord,std::string> cellChecksums_;
    mutable std::map<ri::CellCoord,HeightTile> heightCache_;
    mutable std::uint64_t access_{}, reads_{}, evictions_{};
    std::size_t cacheBudget_{};
    std::optional<float> height(float x,float z,float margin) const;
    std::vector<studio::Collider> solids;
    std::vector<studio::Collider> fortified, gated, gatedFortified;
    const std::vector<studio::Collider>& colliders(int baseLevel,bool gateClosed) const;
};

studio::Json coordinates(studio::Vec value);
}
