#pragma once

#include "../studio/studio.hpp"
#include "animation.hpp"
#include "environment.hpp"
#include "features.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ri {

using studio::Json;
using studio::Vec;
using studio::Rotation;
namespace fs = std::filesystem;
using Entity = std::uint32_t;

struct Transform {
    Vec position;
    Rotation rotation;
};

enum class BodyKind { character, scenery, terrain, dynamic, fixed };

struct Body {
    BodyKind kind;
    Vec half;
    float mass = 0;
    Vec velocity{};
};

struct Renderable {
    int sceneIndex = -1;
    studio::Color color{161,140,100};
    bool visible=true;
    std::optional<Vec> replicatedAngles;
};

// Identidade e componentes têm vida útil separada. A lista de IDs mantém a ordem do replay.
class Registry {
public:
    Entity create(std::string id, std::string label);
    void remove(Entity entity);
    Entity find(const std::string& id) const;
    const std::string& id(Entity entity) const;
    const std::string& label(Entity entity) const;
    const std::vector<Entity>& entities() const { return order_; }

    std::unordered_map<Entity, Transform> transforms;
    std::unordered_map<Entity, Body> bodies;
    std::unordered_map<Entity, Renderable> renderables;

private:
    Entity next_ = 1;
    std::vector<Entity> order_;
    std::unordered_map<Entity, std::string> ids_, labels_;
    std::unordered_map<std::string, Entity> lookup_;
};

struct AuthoredBody {
    std::string id, label;
    Transform transform;
    Body body;
    Renderable visual;
};

struct Project {
    studio::Document source;
    std::vector<AuthoredBody> additions;
    std::optional<StreamConfig> stream;
    Atmosphere atmosphere;
    MotionGraph motion;
};

AuthoredBody parseBody(const Json& data);
Project loadProject(const fs::path& path);
Project parseWorld(const fs::path& path,const Json& data);
Json editProject(const fs::path& path, const std::string& operation, const std::string& argument);
Json readJson(const fs::path& path);
Vec readVec(const Json& data, float limit);
Json vectorJson(Vec vector);

class World {
public:
    explicit World(Project project);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    void step(Vec desiredVelocity);
    void replicateActor(const Transform& transform,float speed,float elapsed,bool visible);
    void replicateObject(const std::string& id,std::optional<Vec> position,Vec angles,bool visible);
    bool actorVisible() const { return actorVisible_; }
    Entity spawn(const AuthoredBody& body);
    void destroy(Entity entity);
    Json contacts() const;
    void force(Entity entity, Vec force);
    Json raycast(Vec start, Vec end) const;
    Json inspect(Entity entity) const;
    Json list() const;
    Json snapshot() const;
    const Registry& registry() const { return registry_; }
    const studio::Scene& scene() const { return project_.source.scene; }
    const studio::Document& source() const { return project_.source; }
    const CellStream* stream() const { return cells_.get(); }
    const Animator& animation() const { return animation_; }
    const Atmosphere& atmosphere() const { return atmosphere_; }
    const Dust& particles() const { return particles_; }
    void handLayer(bool active) { animation_.reach(active); }
    void emitDust(int count);
    void setFace(const Json& weights) { effects_.face(weights); }
    void placeEffects();
    void toggleRagdoll(Vec velocity);
    const SceneEffects& effects() const { return effects_; }
    const CpuProfile& profile() const { return profile_; }
    std::vector<Vec> characterVertices() const;
    Entity player() const { return player_; }

    static constexpr float timestep = 1.f / 60.f;

private:
    void streamNear(Vec position);
    std::optional<float> floor(float x,float z) const;
    class Physics;
    Project project_;
    Registry registry_;
    Entity player_{};
    std::uint64_t tick_{};
    std::unique_ptr<Physics> physics_;
    std::unique_ptr<CellStream> cells_;
    std::map<CellCoord,Entity> cellBodies_;
    Animator animation_;
    Atmosphere atmosphere_;
    Dust particles_;
    SceneEffects effects_;
    CpuProfile profile_;
    bool actorVisible_=true;
};

Json replay(World& world, const Json& document, const std::optional<std::string>& stopAt={});
}
