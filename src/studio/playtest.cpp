#include "studio.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace studio {
PlaySession::PlaySession(Scene& scene)
    : authored_(scene.entities),colliders_(buildColliders(scene)),
      opened_(scene.entities.size()),collected_(scene.entities.size()) {}

void PlaySession::restore(Scene& scene) const { scene.entities=authored_; }

int PlaySession::nearby(const Scene& scene) const {
    int result=-1;
    float best=1.85f;
    const auto eye=scene.worldPoint(scene.actor,{0,1.15f,0});
    for(int i=0;i<int(scene.entities.size());++i) {
        const auto& e=scene.entities[i];
        if(e.interaction==Interaction::none || collected_[i]) continue;
        const auto object=scene.worldPoint(i,{e.interaction==Interaction::door?.57f:0.f,.92f,0});
        const auto distance=std::hypot(object.x-eye.x,object.z-eye.z);
        if(distance>=best) continue;
        if(std::abs(object.y-eye.y)>1.5f) continue;
        // Oponente de interação deve estar acessível, inclusive sem atravessar paredes.
        if(cameraClearance(eye,object,colliders_,i)<.89f) continue;
        result=i;
        best=distance;
    }
    return result;
}

std::string PlaySession::interact(Scene& scene) {
    const int id=nearby(scene);
    if(id<0) return "nothing_nearby";
    auto& e=scene.entities[id];
    switch(e.interaction) {
        case Interaction::door: {
            const bool open=!opened_[id];
            const auto angle=authored_[id].rotation.y+(open?e.swing:0.f);
            e.rotation.y=std::remainder(angle,360.f);
            auto updated=buildColliders(scene);
            // Se a pose final ocupar o personagem, mantém a porta na posição anterior.
            const auto foot=scene.worldPoint(scene.actor,{});
            bool obstructed=false;
            for(const auto& box:updated) if(box.entity==id) {
                const auto p=foot-box.center;
                const float dx=std::max(0.f,std::abs(dot(p,box.axes.x))-box.half.x);
                const float dz=std::max(0.f,std::abs(dot(p,box.axes.z))-box.half.z);
                if(foot.y+1.72f>box.center.y-box.half.y && foot.y+.14f<box.center.y+box.half.y &&
                   std::hypot(dx,dz)<.26f) obstructed=true;
            }
            if(obstructed) {
                e.rotation.y=std::remainder(authored_[id].rotation.y+(open?0.f:e.swing),360.f);
                return "door_obstructed";
            }
            opened_[id]=open;
            colliders_=std::move(updated);
            return open?"door_opened":"door_closed";
        }
        case Interaction::supply:
            collected_[id]=true;
            ++supplies_;
            return "supply_collected";
        case Interaction::radio:
            if(complete_) return "mission_already_completed";
            if(!supplies_) return "radio_needs_supply";
            complete_=true;
            return "mission_completed";
        default: return "nothing_nearby";
    }
}

bool PlaySession::motion(Scene& scene,Vec displacement,bool crouching) const {
    auto& actor=scene.entities[scene.actor];
    const auto initial=actor.position;
    actor.position=moveCharacter(scene.terrain,colliders_,initial,displacement,.26f,crouching?1.12f:1.72f);
    const auto difference=actor.position-initial-displacement;
    return dot(difference,difference)>.0001f;
}

Json playMoves(Scene& scene,PlaySession& play,const fs::path& path) {
    std::ifstream input(path);
    if(!input) throw std::runtime_error("cannot open playtest script");
    const auto commands=Json::parse(input);
    if(!commands.is_array() || commands.empty() || commands.size()>256)
        throw std::runtime_error("playtest script needs between 1 and 256 steps");
    auto steps=Json::array();
    auto coord=[](const Json& data,const char* key) {
        const auto value=data.at(key).get<float>();
        if(!std::isfinite(value) || std::abs(value)>100) throw std::runtime_error("invalid playtest movement");
        return value;
    };
    for(const auto& step:commands) {
        const auto op=step.at("op").get<std::string>();
        Json result{{"op",op}};
        if(op=="move") result["blocked"]=play.motion(scene,{coord(step,"dx"),0,coord(step,"dz")},step.value("crouch",false));
        else if(op=="look") {
            const auto yaw=step.at("yaw").get<float>();
            if(!std::isfinite(yaw) || std::abs(yaw)>180) throw std::runtime_error("invalid playtest yaw");
            scene.entities[scene.actor].rotation.y=yaw;
        } else if(op=="use") result["event"]=play.interact(scene);
        else throw std::runtime_error("unknown playtest script operation");
        const auto pos=scene.entities[scene.actor].position;
        result["position"]={pos.x,scene.terrain.height(pos.x,pos.z)+pos.y,pos.z};
        steps.push_back(std::move(result));
    }
    return {{"ok",true},{"supplies",play.supplies()},{"complete",play.finished()},{"steps",steps}};
}
}
