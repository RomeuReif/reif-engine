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
    if (world.at("schemaVersion") != 1 ||
        !world.at("entities").is_array() || !world.at("entities").empty())
        throw std::runtime_error("multiplayer does not support World physics additions");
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
    std::string cellIdentity;
    if(world.contains("streaming")) {
        if(studioGameplay) throw std::runtime_error("Studio interaction sessions require a finite scene");
        const auto& settings=world.at("streaming");
        const auto config=ri::parseStreamConfig(file.parent_path(),settings);
        cells_.emplace(config);
        const auto diameter=2*config.radius+1;
        cacheBudget_=std::size_t(diameter*diameter)*spawns.size();
        cellIdentity=settings.dump();
        // Keep only fingerprints at startup. Samples enter the cache on demand.
        for(int z=config.min.z;z<=config.max.z;++z) for(int x=config.min.x;x<=config.max.x;++x) {
            const ri::CellCoord id{x,z};
            const auto data=cells_->read(id);
            cells_->parseHeights(data);
            auto digest=checksum(data.dump());
            cellIdentity+=digest;
            cellChecksums_.emplace(id,std::move(digest));
        }
        cellIdentity="|streaming|"+checksum(cellIdentity);
    }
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
    fingerprint = checksum(scene.data.dump() + rules.dump() + geometry.dump() + (survival.is_null()?std::string{}:survival.dump()) + (quest.is_null()?std::string{}:quest.dump()) + (studioGameplay?"|studio-gameplay":"") + cellIdentity);
}

studio::Vec Level::point(const studio::Json& data) const {
    if (!data.is_array() || data.size()!=2 || !data[0].is_number() || !data[1].is_number())
        throw std::runtime_error("expected [x,z] coordinates");
    const auto x=data[0].get<float>(), z=data[1].get<float>();
    const auto y=height(x,z,.26f);
    if(!y) throw std::runtime_error("coordinates outside walkable sector");
    return {x,*y,z};
}

std::optional<float> Level::height(float x,float z,float margin) const {
    if(!std::isfinite(x) || !std::isfinite(z)) return std::nullopt;
    if(!cells_) {
        const auto& terrain=scene.scene.terrain;
        const auto lo=terrain.origin+margin,hi=terrain.origin+(terrain.n-1)*terrain.step-margin;
        if(x<lo || z<lo || x>hi || z>hi) return std::nullopt;
        return terrain.height(x,z);
    }
    if(!cells_->contains(x-margin,z-margin) || !cells_->contains(x+margin,z+margin))
        return std::nullopt;
    const auto id=cells_->coordinate(x,z);
    auto found=heightCache_.find(id);
    if(found==heightCache_.end()) {
        const auto data=cells_->read(id);
        if(checksum(data.dump())!=cellChecksums_.at(id))
            throw std::runtime_error("stream cell changed while multiplayer world was running");
        auto samples=cells_->parseHeights(data);
        if(heightCache_.size()>=cacheBudget_) {
            const auto oldest=std::ranges::min_element(heightCache_,{},[](const auto& entry) {
                return entry.second.lastUse;
            });
            heightCache_.erase(oldest);
            ++evictions_;
        }
        found=heightCache_.emplace(id,HeightTile{std::move(samples),0}).first;
        ++reads_;
    }
    found->second.lastUse=++access_;
    return cells_->sample(id,found->second.heights,x,z);
}

Json Level::streaming() const {
    if(!cells_) return nullptr;
    return {{"resident",heightCache_.size()},{"budget",cacheBudget_},{"catalog",cellChecksums_.size()},
            {"loads",reads_},{"evicted",evictions_}};
}

const std::vector<studio::Collider>& Level::colliders(int baseLevel,bool gateClosed) const {
    if(gateClosed && !quest.is_null()) return baseLevel?gatedFortified:gated;
    return baseLevel?fortified:solids;
}

studio::Vec Level::move(Vec from, Vec delta, int baseLevel,bool gateClosed) const {
    const auto local=studio::moveCharacter([this](float x,float z,float margin) {
        return height(x,z,margin);
    },colliders(baseLevel,gateClosed),{from.x,0,from.z},delta);
    return {local.x,height(local.x,local.z,0).value(),local.z};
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
