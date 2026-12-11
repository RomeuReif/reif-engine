#include <chrono>
#include "world.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace ri {
namespace {

constexpr JPH::ObjectLayer fixedLayer=0, movingLayer=1;
constexpr JPH::BroadPhaseLayer fixedBroad{0}, movingBroad{1};

JPH::Vec3 native(Vec p) { return {p.x,p.y,p.z}; }
Vec fromJolt(JPH::Vec3Arg v) { return {v.GetX(),v.GetY(),v.GetZ()}; }

JPH::Quat quaternion(Rotation axes) {
    return JPH::Mat44(JPH::Vec4(axes.x.x,axes.x.y,axes.x.z,0),
                      JPH::Vec4(axes.y.x,axes.y.y,axes.y.z,0),
                      JPH::Vec4(axes.z.x,axes.z.y,axes.z.z,0),
                      JPH::Vec4(0,0,0,1)).GetQuaternion();
}

class Layers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return layer==movingLayer?movingBroad:fixedBroad;
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer==movingBroad?"dynamic":"static";
    }
#endif
};
class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a,JPH::BroadPhaseLayer b) const override {
        return a==movingLayer || b==movingBroad;
    }
};
class PairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a,JPH::ObjectLayer b) const override {
        return a==movingLayer || b==movingLayer;
    }
};

struct JoltInstance {
    JoltInstance() {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance=new JPH::Factory();
        JPH::RegisterTypes();
    }
    ~JoltInstance() {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance=nullptr;
    }
    static void init() { static const JoltInstance instance; }
};

const char* name(BodyKind kind) {
    switch (kind) {
        case BodyKind::character: return "character";
        case BodyKind::scenery: return "static scenery";
        case BodyKind::terrain: return "static terrain";
        case BodyKind::dynamic: return "dynamic";
        case BodyKind::fixed: return "fixed";
    }
    return "unknown";
}

Json idJson(const Registry& registry,Entity e) {
    return {{"id",registry.id(e)},{"label",registry.label(e)}};
}
}

class World::Physics {
public:
    Physics(): temp_(12*1024*1024),jobs_(JPH::cMaxPhysicsJobs) {
        system_.Init(4096,0,8192,4096,layers_,broad_,pairs_);
    }

    void terrain(Entity entity,const studio::Mesh& mesh,bool owned=false) {
        JPH::VertexList vertices;
        JPH::IndexedTriangleList indices;
        for(const auto p:mesh.vertices) vertices.emplace_back(p.x,p.y,p.z);
        for(const auto& triangle:mesh.faces) {
            const auto& f=triangle.vertices;
            indices.emplace_back(f[0],f[1],f[2],0);
        }
        JPH::MeshShapeSettings settings(std::move(vertices),std::move(indices));
        const auto shape=settings.Create();
        if(shape.HasError()) throw std::runtime_error("Jolt terrain: "+std::string(shape.GetError().c_str()));
        add(entity,shape.Get(),{},false,0,owned);
    }

    void box(Entity entity,const Transform& transform,const Body& body,bool own=false) {
        const auto half=body.half;
        constexpr float minHalf=.005f;
        JPH::RefConst<JPH::Shape> shape=new JPH::BoxShape(JPH::Vec3(
            std::max(half.x,minHalf),std::max(half.y,minHalf),std::max(half.z,minHalf)),.004f);
        add(entity,shape,transform,body.kind==BodyKind::dynamic,body.mass,own);
    }

    void player(Vec spawn) {
        JPH::RefConst<JPH::Shape> capsule=new JPH::CapsuleShape(.60f,.26f);
        JPH::CharacterVirtualSettings settings;
        settings.mShape=new JPH::RotatedTranslatedShape(JPH::Vec3(0,.86f,0),JPH::Quat::sIdentity(),capsule);
        settings.mSupportingVolume=JPH::Plane(JPH::Vec3::sAxisY(),-.26f);
        settings.mMaxSlopeAngle=JPH::DegreesToRadians(48);
        settings.mMaxStrength=460.f;
        settings.mMass=78.f;
        character_=std::make_unique<JPH::CharacterVirtual>(&settings,native(spawn),
                    JPH::Quat::sIdentity(),&system_);
        system_.OptimizeBroadPhase();
    }

    void step(Vec desired,Registry& registry,Entity player) {
        const auto gravity=system_.GetGravity();
        const auto prior=character_->GetLinearVelocity();
        const bool onGround=character_->GetGroundState()==JPH::CharacterBase::EGroundState::OnGround;
        auto velocity=JPH::Vec3(desired.x,onGround?0.f:prior.GetY(),desired.z)+gravity*timestep;
        if(onGround) velocity+=character_->GetGroundVelocity();
        character_->SetLinearVelocity(velocity);
        JPH::CharacterVirtual::ExtendedUpdateSettings settings;
        settings.mWalkStairsStepUp=JPH::Vec3(0,.23f,0);
        character_->ExtendedUpdate(timestep,gravity,settings,
            system_.GetDefaultBroadPhaseLayerFilter(movingLayer),
            system_.GetDefaultLayerFilter(movingLayer),{},{},temp_);
        const auto result=system_.Update(timestep,1,&temp_,&jobs_);
        if(result!=JPH::EPhysicsUpdateError::None) throw std::runtime_error("Jolt update capacity exceeded");
        registry.transforms.at(player).position=fromJolt(character_->GetPosition());
        registry.bodies.at(player).velocity=fromJolt(character_->GetLinearVelocity());
        auto& api=system_.GetBodyInterface();
        for(const auto entity:registry.entities()) {
            auto body=registry.bodies.find(entity);
            if(body==registry.bodies.end() || body->second.kind!=BodyKind::dynamic) continue;
            const auto handle=handles_.at(entity);
            JPH::RVec3 position;
            JPH::Quat rotation;
            api.GetPositionAndRotation(handle,position,rotation);
            const auto matrix=JPH::Mat44::sRotation(rotation);
            registry.transforms.at(entity)={fromJolt(position),
                {fromJolt(matrix.GetAxisX()),fromJolt(matrix.GetAxisY()),fromJolt(matrix.GetAxisZ())}};
            body->second.velocity=fromJolt(api.GetLinearVelocity(handle));
        }
    }

    void destroy(Entity entity) {
        auto& api=system_.GetBodyInterface();
        const auto body=handles_.at(entity);
        api.RemoveBody(body);
        api.DestroyBody(body);
        handles_.erase(entity);
    }
    Json contacts(const Registry& registry) const {
        std::vector<Entity> ids;
        for(const auto& contact:character_->GetActiveContacts()) {
            if(contact.mHadCollision && !contact.mBodyB.IsInvalid())
                ids.push_back(static_cast<Entity>(contact.mUserData));
        }
        std::ranges::sort(ids);
        ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
        auto touches=Json::array();
        for(const auto id:ids) if(std::ranges::find(registry.entities(),id)!=registry.entities().end())
            touches.push_back(registry.id(id));
        return touches;
    }

    void force(Entity entity,Vec force) {
        system_.GetBodyInterface().AddForce(handles_.at(entity),native(force),JPH::EActivation::Activate);
    }

    Json raycast(const Registry& registry,Vec point,Vec target) const {
        if(dot(target-point,target-point)<1e-8f) throw std::runtime_error("ray needs distinct endpoints");
        const JPH::RRayCast ray{native(point),native(target-point)};
        JPH::RayCastResult hit;
        if(!system_.GetNarrowPhaseQuery().CastRay(ray,hit)) return {{"hit",false}};
        const auto entity=static_cast<Entity>(system_.GetBodyInterface().GetUserData(hit.mBodyID));
        return {{"hit",true},{"entity",registry.id(entity)},{"fraction",hit.mFraction},
                {"position",vectorJson(fromJolt(ray.GetPointOnRay(hit.mFraction)))}};
    }

private:
    void add(Entity entity,const JPH::Shape* shape,const Transform& transform,bool dynamic,float mass,bool own) {
        JPH::BodyCreationSettings body(shape,native(transform.position),quaternion(transform.rotation),
            dynamic?JPH::EMotionType::Dynamic:JPH::EMotionType::Static,dynamic?movingLayer:fixedLayer);
        body.mUserData=entity;
        body.mFriction=.65f;
        if(dynamic) {
            body.mOverrideMassProperties=JPH::EOverrideMassProperties::CalculateInertia;
            body.mMassPropertiesOverride.mMass=mass;
            body.mMotionQuality=JPH::EMotionQuality::LinearCast;
        }
        const auto handle=system_.GetBodyInterface().CreateAndAddBody(body,
            dynamic?JPH::EActivation::Activate:JPH::EActivation::DontActivate);
        if(handle.IsInvalid()) throw std::runtime_error("physics body capacity exceeded");
        if(own) handles_.emplace(entity,handle);
    }

    Layers layers_;
    BroadFilter broad_;
    PairFilter pairs_;
    JPH::TempAllocatorImpl temp_;
    JPH::JobSystemSingleThreaded jobs_;
    JPH::PhysicsSystem system_;
    std::unique_ptr<JPH::CharacterVirtual> character_;
    std::unordered_map<Entity,JPH::BodyID> handles_;
};

World::World(Project project):project_(std::move(project)),animation_(project_.motion),atmosphere_(project_.atmosphere) {
    JoltInstance::init();
    physics_=std::make_unique<Physics>();
    if(project_.stream) {
        cells_=std::make_unique<CellStream>(*project_.stream);
        streamNear(scene().entities[scene().actor].position);
    } else {
        const auto terrain=registry_.create("@terrain","Terrain");
        registry_.transforms.emplace(terrain,Transform{});
        registry_.bodies.emplace(terrain,Body{BodyKind::terrain,{}});
        registry_.renderables.emplace(terrain,Renderable{-2,{}});
        physics_->terrain(terrain,scene().terrain.mesh());
    }
    std::vector<Entity> mappings;
    for(int i=0;i<int(scene().entities.size());++i) {
        const auto& item=scene().entities[i];
        const Entity key=registry_.create(item.id,item.label);
        mappings.push_back(key);
        Vec position=scene().worldPoint(i,{});
        if(cells_ && i==scene().actor)
            position.y=item.position.y+floor(position.x,position.z).value();
        registry_.transforms.emplace(key,Transform{position,studio::euler(item.rotation)});
        registry_.renderables.emplace(key,Renderable{i,{}});
        if(i==scene().actor) {
            player_=key;
            registry_.bodies.emplace(key,Body{BodyKind::character,{.26f,.86f,.26f},78.f});
        } else if(item.solid) {
            registry_.bodies.emplace(key,Body{BodyKind::scenery,{}});
        }
    }
    for(const auto& box:studio::buildColliders(scene())) {
        physics_->box(mappings.at(box.entity),{box.center,box.axes},{BodyKind::scenery,box.half});
    }
    for(const auto& added:project_.additions) spawn(added);
    physics_->player(registry_.transforms.at(player_).position);
    animation_.step(scene(),registry_.transforms.at(player_),0,0,[this](float x,float z){return floor(x,z);});
}

World::~World()=default;

Entity World::spawn(const AuthoredBody& body) {
    const auto& t=scene().terrain;
    const float end=t.origin+(t.n-1)*t.step;
    const auto p=body.transform.position;
    if(body.id.starts_with("@cell/") || (cells_ ? !cells_->contains(p.x,p.z) :
       (p.x<t.origin || p.x>end || p.z<t.origin || p.z>end)))
        throw std::runtime_error("body outside terrain");
    const auto entity=registry_.create(body.id,body.label);
    try {
        registry_.transforms.emplace(entity,body.transform);
        registry_.bodies.emplace(entity,body.body);
        registry_.renderables.emplace(entity,body.visual);
        physics_->box(entity,body.transform,body.body,true);
    } catch(...) {
        registry_.remove(entity);
        throw;
    }
    return entity;
}

void World::destroy(Entity entity) {
    const auto it=registry_.bodies.find(entity);
    if(it==registry_.bodies.end() ||
       (it->second.kind!=BodyKind::dynamic && it->second.kind!=BodyKind::fixed))
        throw std::runtime_error("only authored rigid bodies can be removed from this world");
    physics_->destroy(entity);
    registry_.remove(entity);
}

Json World::contacts() const { return physics_->contacts(registry_); }

std::optional<float> World::floor(float x,float z) const {
    if(cells_) return cells_->height(x,z);
    return scene().terrain.height(x,z);
}

void World::streamNear(Vec position) {
    if(!cells_) return;
    const auto coordinates=cells_->desired(position);
    const auto retained=[&](CellCoord id) {
        return std::ranges::find(coordinates,id)!=coordinates.end();
    };

    // Carrega e publica cada corpo após desalocar regiões que saíram da janela.
    for(auto it=cells_->active.begin();it!=cells_->active.end();) {
        const auto id=it->first;
        if(retained(id)) { ++it; continue; }
        const auto entity=cellBodies_.at(id);
        physics_->destroy(entity);
        registry_.remove(entity);
        cellBodies_.erase(id);
        it=cells_->active.erase(it);
        ++cells_->unloads;
    }
    for(const auto id:coordinates) {
        if(cells_->active.contains(id)) continue;
        auto cell=cells_->load(id);
        const auto key="@cell/"+std::to_string(id.x)+"/"+std::to_string(id.z);
        const auto entity=registry_.create(key,key);
        try {
            registry_.transforms.emplace(entity,Transform{});
            registry_.bodies.emplace(entity,Body{BodyKind::terrain,{}});
            registry_.renderables.emplace(entity,Renderable{-3,{}});
            physics_->terrain(entity,cell.ground,true);
        } catch(...) {
            registry_.remove(entity);
            throw;
        }
        cellBodies_.emplace(id,entity);
        cells_->active.emplace(id,std::move(cell));
        cells_->visited.insert(id);
    }
    cells_->peak=std::max(cells_->peak,cells_->active.size());
}

void World::emitDust(int count) {
    if(count<1 || count>96) throw std::runtime_error("dust emission outside budget");
    particles_.emit(registry_.transforms.at(player_).position,count);
}

void World::replicateObject(const std::string& id,std::optional<Vec> position,Vec angles,bool visible) {
    const auto key=registry_.find(id);
    auto& renderable=registry_.renderables.at(key);
    auto& transform=registry_.transforms.at(key);
    renderable.visible=visible;
    renderable.replicatedAngles=angles;
    if(position) transform.position=*position;
    transform.rotation=studio::euler(angles);
}

void World::replicateActor(const Transform& transform,float speed,float elapsed,bool visible) {
    streamNear(transform.position);
    actorVisible_=visible;
    registry_.transforms.at(player_)=transform;
    animation_.step(scene(),transform,speed,elapsed,[this](float x,float z){return floor(x,z);});
}

void World::placeEffects() {
    effects_.place(registry_.transforms.at(player_).position,
        [this](float x,float z){return floor(x,z);});
}

void World::toggleRagdoll(Vec velocity) {
    effects_.fall(scene(), animation_.skin(), registry_.transforms.at(player_), velocity);
}

std::vector<Vec> World::characterVertices() const {
    return effects_.deform(scene(), animation_.skin(), registry_.transforms.at(player_));
}

void World::step(Vec desired) {
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    if(effects_.ragdollActive()) desired={};
    auto before=registry_.transforms.at(player_).position;
    if(cells_) {
        const auto future=before+desired*timestep;
        if(!cells_->contains(future.x,future.z)) desired={};
    }
    auto& transform=registry_.transforms.at(player_);
    if(std::hypot(desired.x,desired.z)>.001f)
        transform.rotation=studio::euler({0,std::atan2(desired.x,desired.z)*57.2957795f,0});
    if(!effects_.water().vertices.empty()) {
        for(const auto id:registry_.entities()) {
            const auto body=registry_.bodies.find(id);
            if(body==registry_.bodies.end() || body->second.kind!=BodyKind::dynamic) continue;
            const auto p=registry_.transforms.at(id).position;
            if(const auto surface=effects_.waterHeight(p.x,p.z)) {
                const auto& item=body->second;
                const auto submersion=std::clamp((*surface-p.y+item.half.y)/(2*item.half.y),0.f,1.f);
                if(submersion>0)
                    physics_->force(id,(Vec{0,14.f,0}-item.velocity*2.1f)*(item.mass*submersion));
            }
        }
    }
    physics_->step(desired,registry_,player_);
    const auto afterPhysics=Clock::now();
    ++tick_;
    const auto position=transform.position;
    streamNear(position);
    const auto afterStreaming=Clock::now();
    const float speed=std::hypot(position.x-before.x,position.z-before.z)/timestep;
    animation_.step(scene(),registry_.transforms.at(player_),speed,timestep,
        [this](float x,float z){return floor(x,z);});
    const auto afterAnimation=Clock::now();
    atmosphere_.advance(timestep);
    particles_.tick(timestep);
    if(speed>1.7f && tick_%9==0) particles_.emit(position,speed>4?3:1);
    effects_.step(timestep,[this](float x,float z){return floor(x,z);});
    const auto ms=[](auto elapsed){return std::chrono::duration<double,std::milli>(elapsed).count();};
    profile_.sample({ms(afterPhysics-start),ms(afterStreaming-afterPhysics),
        ms(afterAnimation-afterStreaming),ms(Clock::now()-afterAnimation)});
}

void World::force(Entity entity,Vec direction) {
    const auto it=registry_.bodies.find(entity);
    if(it==registry_.bodies.end() || it->second.kind!=BodyKind::dynamic)
        throw std::runtime_error("force needs a dynamic body");
    physics_->force(entity,direction);
}

Json World::raycast(Vec origin,Vec to) const { return physics_->raycast(registry_,origin,to); }
Json World::inspect(Entity entity) const {
    Json components=Json::object();
    if(const auto it=registry_.transforms.find(entity);it!=registry_.transforms.end()) {
        const auto& item=it->second;
        components["transform"]={{"position",vectorJson(item.position)},{"basis",
            {vectorJson(item.rotation.x),vectorJson(item.rotation.y),vectorJson(item.rotation.z)}}};
    }
    if(const auto it=registry_.bodies.find(entity);it!=registry_.bodies.end()) {
        const auto& item=it->second;
        auto body=Json{{"kind",name(item.kind)},{"massKg",item.mass},{"velocity",vectorJson(item.velocity)}};
        if(item.kind!=BodyKind::scenery && item.kind!=BodyKind::terrain)
            body["halfExtents"]=vectorJson(item.half);
        components["body"]=std::move(body);
    }
    if(const auto it=registry_.renderables.find(entity);it!=registry_.renderables.end())
        components["renderable"]={{"sceneIndex",it->second.sceneIndex}};
    auto result=idJson(registry_,entity);
    result["components"]=std::move(components);
    return result;
}
Json World::list() const {
    Json rows=Json::array();
    for(const auto entity:registry_.entities()) rows.push_back(idJson(registry_,entity));
    return rows;
}
Json World::snapshot() const {
    Json entities=Json::object();
    for(const auto entity:registry_.entities()) {
        const auto it=registry_.bodies.find(entity);
        if(it!=registry_.bodies.end() &&
           (it->second.kind==BodyKind::character || it->second.kind==BodyKind::dynamic))
            entities[registry_.id(entity)]=inspect(entity).at("components");
    }
    Json state={{"tick",tick_},{"entities",entities},{"animation",animation_.inspect()},
        {"environment",{{"hour",atmosphere_.hour},{"sun",vectorJson(atmosphere_.light)},
        {"ambient",atmosphere_.ambient},{"particles",particles_.live().size()},{"emitted",particles_.emitted()}}}};
    auto effects=effects_.inspect();
    const auto mesh=characterVertices();
    float displacement=0;
    for(std::size_t i=0;i<mesh.size();++i) {
        const auto delta=mesh[i]-animation_.skin().vertices[i];
        displacement=std::max(displacement,std::sqrt(dot(delta,delta)));
    }
    effects["meshDisplacement"]=displacement;
    state["features"]=std::move(effects);
    if(cells_) state["streaming"]=cells_->inspect();
    return state;
}
} // namespace ri
