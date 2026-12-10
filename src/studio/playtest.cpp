#include "studio.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace studio {
PlaySession::PlaySession(Scene& scene)
    : authored_(scene.entities),colliders_(buildColliders(scene)),
      opened_(scene.entities.size()),collected_(scene.entities.size()) {}

void PlaySession::restore(Scene& scene) const { scene.entities=authored_; }

bool PlaySession::inReach(const Scene& scene,int index) const {
    const auto& e=scene.entities[index];
    if(e.interaction==Interaction::none || collected_[index]) return false;
    const auto eye=scene.worldPoint(scene.actor,{0,1.15f,0});
    const auto object=scene.worldPoint(index,{e.interaction==Interaction::door?.57f:0.f,.92f,0});
    return std::hypot(object.x-eye.x,object.z-eye.z)<1.85f &&
        std::abs(object.y-eye.y)<=1.5f && cameraClearance(eye,object,colliders_,index)>=.89f;
}

int PlaySession::nearby(const Scene& scene) const {
    int result=-1;
    float best=1.85f;
    const auto eye=scene.worldPoint(scene.actor,{0,1.15f,0});
    for(int i=0;i<int(scene.entities.size());++i) {
        if(!inReach(scene,i)) continue;
        const auto& e=scene.entities[i];
        const auto object=scene.worldPoint(i,{e.interaction==Interaction::door?.57f:0.f,.92f,0});
        const auto distance=std::hypot(object.x-eye.x,object.z-eye.z);
        if(distance<best) { best=distance; result=i; }
    }
    return result;
}

std::string PlaySession::interact(Scene& scene,const std::string& target) {
    int id=-1;
    if(target.empty()) id=nearby(scene);
    else {
        const auto it=std::ranges::find(scene.entities,target,&Entity::id);
        if(it==scene.entities.end() || !inReach(scene,int(it-scene.entities.begin())))
            return "target_unavailable";
        id=int(it-scene.entities.begin());
    }
    if(id<0) return "nothing_nearby";
    auto& e=scene.entities[id];
    const auto kind=e.interaction;
    const auto& rules=e.rules;
    if((kind==Interaction::radio && opened_[id]) || (kind==Interaction::container && opened_[id]))
        return kind==Interaction::radio?"mission_already_completed":"container_already_open";
    if(!(kind==Interaction::door && opened_[id])) {
        if(!rules.requiresItem.empty() && inventory_.value(rules.requiresItem,0)==0)
            return "requires_item";
        if(!rules.requiresEntity.empty()) {
            const auto dependency=std::ranges::find(scene.entities,rules.requiresEntity,&Entity::id);
            if(dependency==scene.entities.end() || !opened_[dependency-scene.entities.begin()])
                return "requires_entity";
        }
    }
    const auto consume=[&] {
        if(rules.consumeRequiredItem) inventory_[rules.requiresItem]=inventory_.at(rules.requiresItem).get<int>()-1;
    };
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
        case Interaction::radio: {
            const bool authored=!rules.requiresItem.empty() || !rules.requiresEntity.empty();
            if(!authored && complete_) return "mission_already_completed";
            if(!authored && !supplies_) return "radio_needs_supply";
            consume();
            opened_[id]=true;
            complete_=true;
            return "mission_completed";
        }
        case Interaction::item:
        case Interaction::container:
            consume();
            inventory_[rules.grantsItem]=inventory_.value(rules.grantsItem,0)+1;
            if(kind==Interaction::item) collected_[id]=true;
            else opened_[id]=true;
            return kind==Interaction::item?"item_collected":"container_opened";
        case Interaction::hazard:
            consume();
            e.solid=false;
            e.lightRadius=0;
            opened_[id]=collected_[id]=true;
            colliders_=buildColliders(scene);
            return "hazard_extinguished";
        default: return "nothing_nearby";
    }
}

Json PlaySession::state(const Scene& scene) const {
    auto objects=Json::object();
    for(std::size_t i=0;i<scene.entities.size();++i) {
        const auto& e=scene.entities[i];
        const char* status=nullptr;
        switch(e.interaction) {
            case Interaction::door:
            case Interaction::container: status=opened_[i]?"open":"closed"; break;
            case Interaction::radio: status=opened_[i]?"complete":"waiting"; break;
            case Interaction::hazard: status=opened_[i]?"extinguished":"active"; break;
            case Interaction::item:
            case Interaction::supply: status=collected_[i]?"collected":"available"; break;
            default: break;
        }
        if(status) objects[e.id]={{"state",status},{"solid",e.solid}};
    }
    const auto position=scene.worldPoint(scene.actor,{});
    return {{"player",{{"inventory",inventory_},{"position",{position.x,position.y,position.z}}}},
            {"objects",objects},{"complete",complete_}};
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
    auto checks=Json::array();
    bool passed=true;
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
        } else if(op=="use") result["event"]=play.interact(scene,step.value("target",std::string{}));
        else if(op=="assert") {
            const auto pointer=Json::json_pointer(step.at("path").get<std::string>());
            const auto snapshot=play.state(scene);
            const bool exists=snapshot.contains(pointer);
            const auto observed=exists?snapshot.at(pointer):Json(nullptr);
            const bool ok=exists && observed==step.at("equals");
            passed=passed && ok;
            checks.push_back({{"ok",ok},{"path",step.at("path")},{"expected",step.at("equals")},{"actual",observed}});
        }
        else throw std::runtime_error("unknown playtest script operation");
        const auto check=[&](const char* expectation,const char* field) {
            if(!step.contains(expectation)) return;
            const auto observed=result.value(field,Json(nullptr));
            const bool ok=observed==step.at(expectation);
            passed=passed && ok;
            checks.push_back({{"ok",ok},{"expected",step.at(expectation)},{"actual",observed}});
        };
        check("expectEvent","event");
        check("expectBlocked","blocked");
        const auto pos=scene.entities[scene.actor].position;
        result["position"]={pos.x,scene.terrain.height(pos.x,pos.z)+pos.y,pos.z};
        steps.push_back(std::move(result));
    }
    return {{"ok",passed},{"supplies",play.supplies()},{"complete",play.finished()},{"steps",steps},{"checks",checks},{"state",play.state(scene)}};
}
}
