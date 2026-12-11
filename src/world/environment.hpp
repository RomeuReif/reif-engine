#pragma once

#include "../studio/studio.hpp"
#include <map>
#include <optional>
#include <set>

namespace ri {
using studio::Json;
using studio::Vec;
namespace fs = std::filesystem;

struct CellCoord {
    int x{},z{};
    auto operator<=>(const CellCoord&) const=default;
};
struct StreamConfig {
    fs::path folder;
    CellCoord min,max;
    float size{};
    int radius{}, samples{};
};
StreamConfig parseStreamConfig(const fs::path& base,const Json& settings);

struct Cell {
    studio::Mesh ground, scenery;
    std::vector<float> heights;
};
class CellStream {
public:
    explicit CellStream(StreamConfig config): config_(std::move(config)) {}
    std::vector<CellCoord> desired(Vec center) const;
    CellCoord coordinate(float x,float z) const;
    Json read(CellCoord id) const;
    std::vector<float> parseHeights(const Json& data) const;
    float sample(CellCoord id,const std::vector<float>& heights,float x,float z) const;
    Cell load(CellCoord id) const;
    Cell parse(CellCoord id,const Json& data) const;
    std::optional<float> height(float x,float z) const;
    bool contains(float x,float z) const;
    Json inspect() const;
    const StreamConfig& config() const { return config_; }
    std::map<CellCoord,Cell> active;
    std::set<CellCoord> visited;
    std::size_t peak{}, unloads{};
private:
    StreamConfig config_;
};

struct Atmosphere {
    float hour=10, hoursPerSecond=0;
    Vec light{-.65f,.86f,.38f}, color{3.7f,3.1f,2.6f}, sky{.53f,.66f,.70f};
    float ambient=1;
    void advance(float dt);
};
struct Particle {
    Vec position, velocity;
    float remaining, lifetime, size;
};
class Dust {
public:
    void tick(float dt);
    void emit(Vec origin,int count);
    const std::vector<Particle>& live() const { return particles_; }
    std::uint64_t emitted() const { return emitted_; }
private:
    float random();
    std::vector<Particle> particles_;
    std::uint32_t seed_=0xd2a46111;
    std::uint64_t emitted_{};
};
} // namespace ri
