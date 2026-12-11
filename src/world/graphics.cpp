#include "graphics.hpp"

#include <algorithm>
#include <stdexcept>

namespace ri {

studio::Mesh boxMesh(Vec h,studio::Color color) {
    studio::Mesh mesh;
    constexpr Vec corners[]{{-1,-1,-1},{1,-1,-1},{-1,1,-1},{1,1,-1},
                            {-1,-1,1},{1,-1,1},{-1,1,1},{1,1,1}};
    for(const auto p:corners) mesh.vertices.push_back({p.x*h.x,p.y*h.y,p.z*h.z});
    constexpr int quads[][4]{{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{2,6,7,3},{0,1,5,4}};
    for(const auto& f:quads) {
        mesh.faces.push_back({{f[0],f[1],f[2]},color});
        mesh.faces.push_back({{f[0],f[2],f[3]},color});
    }
    return mesh;
}

Json renderFrame(const World& world,const fs::path& output,const std::string& backend,
                 const std::vector<ReplicaObject>* replicas) {
    if(backend!="cpu" && backend!="gpu" && backend!="auto")
        throw std::runtime_error("backend must be cpu, gpu or auto");
    std::string fallback;
    if(backend!="cpu") {
#ifdef ENGINE_GPU
        try {
            return renderGpuFrame(world,output,replicas);
        } catch(const std::runtime_error& error) {
            if(backend=="gpu") throw;
            fallback=error.what();
        }
#else
        if(backend=="gpu") throw std::runtime_error("GPU renderer disabled at build time");
        fallback="GPU renderer disabled at build time";
#endif
    }

    auto frame=world.source();
    auto& scene=frame.scene;
    const auto& ecs=world.registry();
    // Rebasa a janela de células para o mesmo sistema de coordenadas do viewport CPU.
    Vec offset{};
    if(const auto* stream=world.stream()) {
        const auto& config=stream->config();
        const auto root=ecs.transforms.at(world.player()).position;
        const float x=(std::floor(root.x/config.size)-config.radius)*config.size;
        const float z=(std::floor(root.z/config.size)-config.radius)*config.size;
        offset={x,0,z};
        auto& terrain=scene.terrain;
        terrain.n=(config.radius*2+1)*(config.samples-1)+1;
        terrain.origin=0;
        terrain.step=config.size/(config.samples-1);
        terrain.heights.clear();
        CellCoord min=stream->active.begin()->first,max=min;
        for(const auto& [coord,cell]:stream->active) {
            min={std::min(min.x,coord.x),std::min(min.z,coord.z)};
            max={std::max(max.x,coord.x),std::max(max.z,coord.z)};
        }
        const auto boundary=[&](float value,int lo,int hi) {
            return std::clamp(value,lo*config.size+.0001f,(hi+1)*config.size-.0001f);
        };
        for(int row=0;row<terrain.n;++row) for(int col=0;col<terrain.n;++col) {
            const float sampleX=boundary(x+col*terrain.step,min.x,max.x);
            const float sampleZ=boundary(z+row*terrain.step,min.z,max.z);
            terrain.heights.push_back(stream->height(sampleX,sampleZ).value_or(root.y));
        }
        for(const auto& [cell,content]:stream->active) {
            auto model=content.scenery;
            const auto ground=terrain.height(0,0);
            for(auto& vertex:model.vertices) vertex=vertex-offset;
            if(model.faces.empty()) continue;
            scene.meshes.push_back(std::move(model));
            scene.entities.push_back({"@scenery","Cell scenery","@chunk",{0,-ground,0},{},1.f});
        }
    }

    auto replicated=Json::array();
    for(const auto entity:ecs.entities()) {
        const auto& visual=ecs.renderables.at(entity);
        if(visual.sceneIndex<=-2) continue;
        const auto& transform=ecs.transforms.at(entity);
        const auto position=transform.position-offset;
        const auto ground=scene.terrain.height(position.x,position.z);
        if(entity==world.player()) {
            scene.rig.mesh.vertices=world.characterVertices();
            if(!world.actorVisible()) scene.rig.mesh.faces.clear();
            std::fill(scene.pose.begin(),scene.pose.end(),Vec{});
            scene.entities[scene.actor].position={position.x,position.y-ground,position.z};
            auto& rotation=scene.entities[scene.actor].rotation;
            rotation={0,std::atan2(transform.rotation.z.x,transform.rotation.z.z)*57.2957795f,0};
        } else if(visual.sceneIndex==-1) {
            auto mesh=boxMesh(ecs.bodies.at(entity).half,visual.color);
            for(auto& vertex:mesh.vertices) vertex=transform.rotation.apply(vertex);
            scene.meshes.push_back(std::move(mesh));
            scene.entities.push_back({ecs.id(entity),ecs.label(entity),"@rigid_box",
                                      {position.x,position.y-ground,position.z},{},1.f});
        } else if(visual.replicatedAngles) {
            auto& item=scene.entities.at(visual.sceneIndex);
            item.position={position.x,position.y-ground,position.z};
            item.rotation=*visual.replicatedAngles;
            if(visual.visible) replicated.push_back("studio/"+ecs.id(entity));
            else {
                scene.meshes.at(visual.sceneIndex).faces.clear();
                item.lightPower=0;
            }
        } else if(world.stream()) {
            scene.entities[visual.sceneIndex].position={position.x,position.y-ground,position.z};
        }
    }
    for(const auto* effect:{&world.effects().cloth(),&world.effects().water()}) {
        if(effect->faces.empty()) continue;
        auto mesh=*effect;
        for(auto& vertex:mesh.vertices) vertex=vertex-offset;
        scene.meshes.push_back(std::move(mesh));
        scene.entities.push_back({"@effect","Scene effect","@effect",{0,-scene.terrain.height(0,0),0},{},1.f});
    }
    if(replicas) {
        for(const auto& object:*replicas) {
            auto mesh=object.avatar?*object.avatar:boxMesh(object.halfExtents,object.color);
            const float scale=object.avatar?scene.entities[scene.actor].scale:1.f;
            for(auto& vertex:mesh.vertices) vertex=object.transform.rotation.apply(vertex*scale);
            auto p=object.transform.position-offset;
            p.y-=scene.terrain.height(p.x,p.z);
            scene.meshes.push_back(std::move(mesh));
            scene.entities.push_back({object.id,object.id,"@net",p,{},1});
            replicated.push_back(object.id);
        }
    }
    studio::capture(frame,output,(world.stream() || replicas)?"runtime":"scene");
    auto result=Json{{"ok",true},{"backend","cpu"},{"file",output.string()}};
    if(replicas) result["submittedNetwork"]=std::move(replicated);
    if(!fallback.empty()) result["fallbackReason"]=fallback;
    return result;
}

} // namespace ri
