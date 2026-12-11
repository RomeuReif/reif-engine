#include "level.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace reif::net {
namespace {
using namespace studio;

Json read(const fs::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("cannot read multiplayer manifest");
    return Json::parse(input);
}

std::string checksum(const std::string& bytes) {
    std::uint64_t value = 14695981039346656037ull;
    for (unsigned char byte : bytes) value = (value ^ byte) * 1099511628211ull;
    std::ostringstream hex;
    hex << std::hex << std::setw(16) << std::setfill('0') << value;
    return hex.str();
}
}

studio::Json coordinates(studio::Vec value) { return {value.x, value.z}; }

Level::Level(const studio::fs::path& file) {
    const auto world = read(file);
    if (world.at("schemaVersion") != 1 || world.contains("streaming") ||
        !world.at("entities").is_array() || !world.at("entities").empty())
        throw std::runtime_error("multiplayer requires a finite scene without World physics additions");
    const fs::path sceneFile(world.at("scene").get<std::string>());
    if (sceneFile.empty() || sceneFile.is_absolute() || sceneFile.has_root_name())
        throw std::runtime_error("multiplayer scene path must be relative");
    scene = studio::load(file.parent_path() / sceneFile);
    const auto& rules = world.at("multiplayer");
    survival=world.value("survival",Json(nullptr));
    quest=world.value("quest",Json(nullptr));
    studioGameplay=world.value("studioGameplay",false);
    if(studioGameplay && (!quest.is_null() || !survival.is_null()))
        throw std::runtime_error("Studio gameplay mode requires a dedicated sector without legacy quest or survival rules");
    if(!quest.is_null() && !quest.is_object()) throw std::runtime_error("quest must be an object");
    const auto& starts = rules.at("spawns");
    if (!starts.is_array() || starts.size() != spawns.size()) throw std::runtime_error("expected two spawn points");
    for (std::size_t i = 0; i < spawns.size(); ++i) spawns[i] = point(starts[i]);
    if (std::hypot(spawns[0].x-spawns[1].x,spawns[0].z-spawns[1].z)<.6f)
        throw std::runtime_error("spawn points overlap");
    loot = point(rules.at("loot"));
    base = point(rules.at("base"));
    const auto& interval = rules.at("respawnMs");
    if (!interval.is_number_integer() || interval < 1000 || interval > 86'400'000)
        throw std::runtime_error("invalid loot respawn duration");
    respawnMs = interval.get<int>();
    solids = studio::buildColliders(scene.scene);
    fortified = solids;
    fortified.push_back(baseWall());
    if(!quest.is_null()) {
        gated=solids;
        gated.push_back(questGate());
        gatedFortified=fortified;
        gatedFortified.push_back(questGate());
    }
    // Include the collision geometry in the compatibility check, including bounds derived from assets.
    auto geometry=Json::array();
    const auto vec=[](Vec p) {
        return Json::array({std::lround(p.x*1000),std::lround(p.y*1000),std::lround(p.z*1000)});
    };
    for (const auto& collider : solids)
        geometry.push_back({vec(collider.center),vec(collider.half),vec(collider.axes.x),
                            vec(collider.axes.y),vec(collider.axes.z)});
    fingerprint = checksum(scene.data.dump() + rules.dump() + geometry.dump() + (survival.is_null()?std::string{}:survival.dump()) + (quest.is_null()?std::string{}:quest.dump()) + (studioGameplay?"|studio-gameplay":""));
}

studio::Vec Level::point(const studio::Json& data) const {
    if (!data.is_array() || data.size()!=2 || !data[0].is_number() || !data[1].is_number())
        throw std::runtime_error("expected [x,z] coordinates");
    const auto x=data[0].get<float>(), z=data[1].get<float>();
    const auto& terrain=scene.scene.terrain;
    const auto lo=terrain.origin+.26f, hi=terrain.origin+(terrain.n-1)*terrain.step-.26f;
    if (!std::isfinite(x) || !std::isfinite(z) || x<lo || z<lo || x>hi || z>hi)
        throw std::runtime_error("coordinates outside walkable sector");
    return {x,terrain.height(x,z),z};
}

const std::vector<studio::Collider>& Level::colliders(int baseLevel,bool gateClosed) const {
    if(gateClosed && !quest.is_null()) return baseLevel?gatedFortified:gated;
    return baseLevel?fortified:solids;
}

studio::Vec Level::move(Vec from, Vec delta, int baseLevel,bool gateClosed) const {
    const auto& terrain=scene.scene.terrain;
    const auto local=studio::moveCharacter(terrain,colliders(baseLevel,gateClosed),{from.x,0,from.z},delta);
    return {local.x,terrain.height(local.x,local.z),local.z};
}

bool Level::reachable(Vec from, Vec to, float distance, int baseLevel,bool gateClosed) const {
    const auto offset=to-from;
    const auto length=std::sqrt(dot(offset,offset));
    if (length>distance) return false;
    if (length<=.24f) return true;
    // cameraClearance returns the fraction of the unobstructed segment.
    return studio::cameraClearance(from+Vec{0,.75f,0},to+Vec{0,.75f,0},
                                   colliders(baseLevel,gateClosed),-2)>=1.f-.24f/length;
}

studio::Collider Level::questGate() const {
    return {point(quest.at("gate"))+Vec{0,.68f,0},{.93f,.68f,.14f},{},-1};
}

studio::Collider Level::baseWall() const {
    return {base+Vec{0,.65f,0},{.93f,.65f,.15f},{},-1};
}
}
