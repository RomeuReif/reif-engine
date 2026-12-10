#include "graphics.hpp"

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

Json renderFrame(const World& world,const fs::path& output,const std::string& backend) {
    if(backend!="cpu" && backend!="gpu" && backend!="auto")
        throw std::runtime_error("backend must be cpu, gpu or auto");
    std::string fallback;
    if(backend!="cpu") {
#ifdef ENGINE_GPU
        try {
            return renderGpuFrame(world,output);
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
    // O mesmo snapshot de física alimenta a captura CPU do Studio e o renderer GPU.
    for(const auto entity:ecs.entities()) {
        const auto& visual=ecs.renderables.at(entity);
        if(visual.sceneIndex==-2) continue;
        const auto& transform=ecs.transforms.at(entity);
        const auto position=transform.position;
        const auto ground=scene.terrain.height(position.x,position.z);
        if(entity==world.player()) {
            scene.entities[scene.actor].position={position.x,position.y-ground,position.z};
            auto& rotation=scene.entities[scene.actor].rotation;
            rotation={0,std::atan2(transform.rotation.z.x,transform.rotation.z.z)*57.2957795f,0};
        } else if(visual.sceneIndex==-1) {
            auto mesh=boxMesh(ecs.bodies.at(entity).half,visual.color);
            for(auto& vertex:mesh.vertices) vertex=transform.rotation.apply(vertex);
            scene.meshes.push_back(std::move(mesh));
            scene.entities.push_back({ecs.id(entity),ecs.label(entity),"@rigid_box",
                                      {position.x,position.y-ground,position.z},{},1.f});
        }
    }
    studio::capture(frame,output,"scene");
    auto result=Json{{"ok",true},{"backend","cpu"},{"file",output.string()}};
    if(!fallback.empty()) result["fallbackReason"]=fallback;
    return result;
}

} // namespace ri
