#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <cmath>
#include <filesystem>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace studio {
using Json = nlohmann::json;
namespace fs = std::filesystem;

struct Vec {
    float x{}, y{}, z{};
    constexpr Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    constexpr Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    constexpr Vec operator*(float s) const { return {x*s,y*s,z*s}; }
};
inline float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline Vec unit(Vec a) { const auto n=std::sqrt(dot(a,a)); return n>1e-7f?a*(1/n):Vec{}; }

struct Rotation {
    Vec x{1,0,0}, y{0,1,0}, z{0,0,1};
    Vec apply(Vec v) const { return x*v.x+y*v.y+z*v.z; }
    Rotation then(Rotation local) const { return {apply(local.x),apply(local.y),apply(local.z)}; }
};
Rotation euler(Vec degrees);

struct Color { int r{},g{},b{}; };
struct Face { std::array<int,3> vertices; Color color; };
struct Mesh { std::vector<Vec> vertices; std::vector<Face> faces; };
struct Terrain {
    int n{};
    float step{}, origin{};
    std::vector<float> heights;
    float height(float x, float z) const;
    Mesh mesh() const;
};

struct Influence { int joint; float weight; };
using Weights = std::vector<Influence>;
struct Bone { std::string id; int parent; Vec bind; };
struct Rig { Mesh mesh; std::vector<Bone> bones; std::vector<Weights> weights; };
struct Skinned { std::vector<Vec> vertices, joints; };
Skinned skin(const Rig& rig, const std::vector<Vec>& pose);
struct CollisionBox { Vec lo, hi; };
enum class Interaction { none, door, supply, radio, item, container, hazard, npc };
struct InteractionRules {
    std::string requiresItem, grantsItem, requiresEntity;
    bool consumeRequiredItem=false;
};
struct NpcRules {
    int hitPoints=1;
    float speed=1.5f;
    std::vector<Vec> patrol;
};
struct DropRule {
    std::string afterDeath;
    int delayTicks=0;
    Vec offset;
    int source=-1;
};
struct Entity {
    std::string id, label, asset;
    Vec position, rotation;
    float scale;
    bool solid{};
    std::vector<CollisionBox> boxes;
    Interaction interaction=Interaction::none;
    float swing=90.f;
    float lightRadius{},lightPower{};
    Color lightColor{};
    int parent=-1;
    InteractionRules rules;
    std::optional<NpcRules> npc;
    std::optional<DropRule> drop;
};
struct Scene {
    std::string id;
    Terrain terrain;
    std::vector<Entity> entities;
    std::vector<Mesh> meshes;
    Rig rig;
    std::vector<Vec> pose;
    int actor{};
    Vec worldPoint(int entity, Vec local) const;
    std::vector<int> hierarchy() const;
};
struct Collider { Vec center, half; Rotation axes; int entity; };
Vec colliderCorner(const Collider& box,int corner);
float cameraClearance(Vec focus, Vec desired, const std::vector<Collider>& colliders,int ignore=-1);
std::vector<Collider> buildColliders(const Scene& scene);
bool colliderOccupiesCharacter(const Collider& box,Vec foot);
Vec moveCharacter(const Terrain& terrain, const std::vector<Collider>& colliders,
                  Vec local, Vec displacement, float radius=.26f, float height=1.72f);
// Bounds are applied to the whole capsule. Missing ground blocks a step.
using GroundSampler = std::function<std::optional<float>(float x,float z,float margin)>;
Vec moveCharacter(const GroundSampler& ground,const std::vector<Collider>& colliders,
                  Vec local,Vec displacement,float radius=.26f,float height=1.72f);
class PlaySession {
public:
    explicit PlaySession(Scene& scene);
    void restore(Scene& scene) const;
    int nearby(const Scene& scene) const;
    std::string interact(Scene& scene,const std::string& target={});
    std::string interact(Scene& scene,const std::string& target,Json& inventory);
    Json state(const Scene& scene) const;
    Json explain(const Scene& scene,const std::string& target) const;
    Json explain(const Scene& scene,const std::string& target,const Json& inventory) const;
    Json checkpoint(const Scene& scene) const;
    void restoreCheckpoint(Scene& scene,const Json& checkpoint);
    bool advance(Scene& scene,int ticks);
    static constexpr int tickRate=60;
    bool visible(int index) const;
    std::int64_t tick() const { return tick_; }
    bool motion(Scene& scene,Vec displacement,bool crouching=false) const;
    const std::vector<Collider>& colliders() const { return colliders_; }
    int supplies() const { return supplies_; }
    bool finished() const { return complete_; }
    bool doorOpen(int value) const { return opened_[value]; }
private:
    struct NpcState {
        int health=0;
        std::size_t waypoint=0;
        std::int64_t deathTick=-1;
    };
    struct DropState {
        std::int64_t spawnTick=-1;
    };
    struct Access {
        const char* denial=nullptr;
        std::optional<float> distance, clearance;
    };
    Json objectState(const Scene& scene,std::size_t index) const;
    Access inspectAccess(const Scene& scene,int index) const;
    const char* ruleDenial(const Scene& scene,int index,const Json& inventory) const;
    int select(const Scene& scene,const std::string& target) const;
    bool spawnDue(Scene& scene);
    std::string hitNpc(Scene& scene,int id);
    std::vector<Entity> authored_;
    std::vector<Collider> colliders_;
    std::vector<bool> opened_,collected_;
    std::vector<NpcState> npcs_;
    std::vector<DropState> drops_;
    std::vector<int> npcIndices_,dropIndices_;
    std::int64_t tick_=0;
    Json inventory_=Json::object();
    int supplies_=0;
    bool complete_=false;
};
Json playMoves(Scene& scene,PlaySession& session,const fs::path& script);
Json playMoves(Scene& scene,PlaySession& session,const Json& commands);
struct Document { fs::path path; Json data; Scene scene; std::string revision; };
Document load(const fs::path& path);
Document load(const fs::path& path,const std::string& source);
Scene parse(const Json& data, const fs::path& base);
Mesh loadObj(const fs::path& path);
Mesh loadMesh(const fs::path& path);
Json cookMesh(const fs::path& obj, const fs::path& output);
Json inspect(const Document& doc);
Json describeRig(const Scene& scene);
Json inspectPose(const Scene& scene);
void mutate(Json& data, const Scene& before, const Json& operation);
std::string save(const fs::path& path, const Json& data, const std::string& revision);
Json patch(const fs::path& path, const fs::path& request, bool apply);

#ifdef ENGINE_WITH_VIDEO
struct ViewState {
    int entity{}, bone{}, vertex = -1;
    int mode{}, listOffset{}, motion{}, movingAxis=-1;
    bool skeleton = true, animated = false, playtest = false;
    bool firstPerson=false, showColliders=false, snap=false;
    int gizmoMode=0;
    const PlaySession* session=nullptr;
    float orbit = .35f, lift = .43f, distance = 6.8f, time{};
    float focusX{}, focusZ{};
    std::string status;
    bool assetPicker{};
    int assetSelection{};
    std::vector<std::string> assets;
};
void capture(const Document& doc, const fs::path& image, const std::string& mode,
             float seconds = 0);
void captureSession(const Document& doc,const PlaySession& session,const fs::path& image,bool firstPerson);
void capturePlay(Document doc,const fs::path& script,const fs::path& image,bool firstPerson);
void editor(Document doc);
#endif
} // namespace studio
