#include "studio_gameplay.hpp"
#include <algorithm>

namespace reif::net {
using studio::Json;
using studio::Vec;
StudioGameplay::StudioGameplay(const Level& level):scene_(level.scene.scene),play_(scene_) {}

StudioGameplay::InteractionResult StudioGameplay::interact(Json& players,const std::string& player,const std::string& target) {
    auto& actor=players.at(player);
    const auto& pos=actor.at("position");
    scene_.entities[scene_.actor].position={pos.at(0).get<float>(),0,pos.at(1).get<float>()};
    const auto before=checkpoint();
    auto diagnostic=play_.explain(scene_,target,actor.at("inventory"));
    const auto event=play_.interact(scene_,target,actor.at("inventory"));
    if(event!="door_opened" && event!="door_closed" && event!="door_obstructed")
        return {event,std::move(diagnostic)};
    const auto obstructed=[&] {
        diagnostic["reason"]="door_obstructed";
        diagnostic["available"]=false;
        return InteractionResult{"door_obstructed",std::move(diagnostic)};
    };
    if(event=="door_obstructed") return obstructed();
    const auto door=std::ranges::find(scene_.entities,target,&studio::Entity::id)-scene_.entities.begin();
    for(const auto& [name,other]:players.items()) {
        if(name==player || other.at("health")==0) continue;
        const auto& coordinate=other.at("position");
        const auto x=coordinate.at(0).get<float>(), z=coordinate.at(1).get<float>();
        const Vec foot{x,scene_.terrain.height(x,z),z};
        if(std::ranges::any_of(play_.colliders(),[&](const studio::Collider& box) {
            return box.entity==door && studio::colliderOccupiesCharacter(box,foot);
        })) {
            restore(before);
            return obstructed();
        }
    }
    return {event,std::move(diagnostic)};
}

Vec StudioGameplay::move(Vec from,Vec delta) {
    auto& actor=scene_.entities[scene_.actor];
    actor.position={from.x,0,from.z};
    play_.motion(scene_,delta);
    return scene_.worldPoint(scene_.actor,{});
}

// The dedicated server pulses at 20 Hz. Studio missions use a 60 Hz rule clock.
void StudioGameplay::advance() { play_.advance(scene_,3); }

Json StudioGameplay::checkpoint() const { return play_.checkpoint(scene_); }
void StudioGameplay::restore(const Json& value) { play_.restoreCheckpoint(scene_,value); }

Json StudioGameplay::snapshot() const {
    auto result=play_.state(scene_);
    result.erase("player");
    auto& objects=result.at("objects");
    for(int index=0;index<int(scene_.entities.size());++index) {
        const auto& entity=scene_.entities[index];
        if(!objects.contains(entity.id)) continue;
        auto& row=objects.at(entity.id);
        const auto p=scene_.worldPoint(index,{});
        if(!row.contains("position") || !row.at("position").is_null())
            row["position"]={p.x,p.y,p.z};
        row["rotation"]={entity.rotation.x,entity.rotation.y,entity.rotation.z};
        row["visible"]=play_.visible(index);
        row["solid"]=entity.solid;
    }
    return result;
}
}
