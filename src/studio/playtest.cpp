#include "studio.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace studio {
PlaySession::PlaySession(Scene& scene)
    : authored_(scene.entities),colliders_(buildColliders(scene)),
      opened_(scene.entities.size()),collected_(scene.entities.size()),
      npcs_(scene.entities.size()),drops_(scene.entities.size()) {
    for(int i=0;i<int(scene.entities.size());++i) {
        const auto& e=scene.entities[i];
        if(e.npc) { npcIndices_.push_back(i); npcs_[i].health=e.npc->hitPoints; }
        if(e.drop) dropIndices_.push_back(i);
    }
}

void PlaySession::restore(Scene& scene) const { scene.entities=authored_; }

bool PlaySession::visible(int index) const {
    return !collected_[index] && (!authored_[index].drop || drops_[index].spawnTick>=0);
}

bool PlaySession::spawnDue(Scene& scene) {
    bool spawned=false;
    for(const int id:dropIndices_) {
        auto& state=drops_[id];
        if(state.spawnTick>=0) continue;
        auto& entity=scene.entities[id];
        const auto& rule=*entity.drop;
        const auto death=npcs_[rule.source].deathTick;
        if(death<0 || tick_-death<rule.delayTicks) continue;
        entity.position=scene.entities[rule.source].position+rule.offset;
        state.spawnTick=tick_;
        spawned=true;
    }
    return spawned;
}

std::string PlaySession::hitNpc(Scene& scene,int id) {
    auto& npc=npcs_[id];
    if(--npc.health>0) return "npc_hit";
    npc.deathTick=tick_;
    opened_[id]=true;
    scene.entities[id].rotation={0,scene.entities[id].rotation.y,87};
    spawnDue(scene);
    return "npc_defeated";
}

bool PlaySession::advance(Scene& scene,int ticks) {
    bool changed=false;
    for(int step=0;step<ticks;++step) {
        ++tick_;
        for(const int id:npcIndices_) {
            auto& npc=npcs_[id];
            auto& entity=scene.entities[id];
            const auto& rules=*entity.npc;
            if(npc.health==0 || rules.patrol.empty()) continue;
            auto to=rules.patrol[npc.waypoint]-entity.position;
            to.y=0;
            const auto distance=std::hypot(to.x,to.z);
            const float travel=rules.speed/float(tickRate);
            if(distance<=travel*.5f) {
                npc.waypoint=(npc.waypoint+1)%rules.patrol.size();
                continue;
            }
            const auto delta=to*(std::min(distance,travel)/distance);
            const auto next=moveCharacter(scene.terrain,colliders_,entity.position,delta);
            const auto actual=next-entity.position;
            if(dot(actual,actual)<.00000001f) continue;
            entity.position=next;
            entity.rotation.y=std::atan2(actual.x,actual.z)*57.2957795f;
            changed=true;
        }
        changed=spawnDue(scene) || changed;
    }
    return changed;
}

PlaySession::Access PlaySession::inspectAccess(const Scene& scene,int index) const {
    const auto& e=scene.entities[index];
    if(e.interaction==Interaction::none) return {"no_interaction"};
    if(e.npc && npcs_[index].health==0) return {"npc_defeated"};
    if(collected_[index]) return {"already_collected"};
    if(!visible(index)) return {npcs_[e.drop->source].deathTick<0?"drop_pending":"drop_scheduled"};
    const auto eye=scene.worldPoint(scene.actor,{0,1.15f,0});
    const auto object=scene.worldPoint(index,{e.interaction==Interaction::door?.57f:0.f,.92f,0});
    const auto distance=std::hypot(object.x-eye.x,object.z-eye.z);
    if(distance>=1.85f || std::abs(object.y-eye.y)>1.5f) return {"out_of_reach",distance};
    const auto clearance=cameraClearance(eye,object,colliders_,index);
    if(clearance<.89f) return {"occluded",distance,clearance};
    return {nullptr,distance,clearance};
}

int PlaySession::nearby(const Scene& scene) const {
    int result=-1;
    float best=1.85f;
    for(int i=0;i<int(scene.entities.size());++i) {
        const auto access=inspectAccess(scene,i);
        if(!access.denial && *access.distance<best) {
            best=*access.distance;
            result=i;
        }
    }
    return result;
}

int PlaySession::select(const Scene& scene,const std::string& target) const {
    if(target.empty()) return nearby(scene);
    const auto entity=std::ranges::find(scene.entities,target,&Entity::id);
    return entity==scene.entities.end()?-1:int(entity-scene.entities.begin());
}

const char* PlaySession::ruleDenial(const Scene& scene,int id,const Json& inventory) const {
    const auto& e=scene.entities[id];
    const auto role=e.interaction;
    const auto& rules=e.rules;
    if(role==Interaction::radio && opened_[id]) return "mission_already_completed";
    if(role==Interaction::container && opened_[id]) return "container_already_open";
    if(role==Interaction::door && opened_[id]) return nullptr;
    if(!rules.requiresItem.empty() && inventory.value(rules.requiresItem,0)==0) return "requires_item";
    if(!rules.requiresEntity.empty()) {
        const auto dependency=std::ranges::find(scene.entities,rules.requiresEntity,&Entity::id);
        if(dependency==scene.entities.end() || !opened_[dependency-scene.entities.begin()])
            return "requires_entity";
    }
    if(role==Interaction::radio && rules.requiresItem.empty() && rules.requiresEntity.empty()) {
        if(complete_) return "mission_already_completed";
        if(!supplies_) return "radio_needs_supply";
    }
    return nullptr;
}

Json PlaySession::explain(const Scene& scene,const std::string& target) const {
    return explain(scene,target,inventory_);
}

Json PlaySession::explain(const Scene& scene,const std::string& target,const Json& inventory) const {
    const auto id=select(scene,target);
    Json result={{"tick",tick_},{"target",target},{"available",false}};
    if(id<0) {
        result["reason"]=target.empty()?"nothing_nearby":"unknown_target";
        return result;
    }
    const auto& e=scene.entities[id];
    const auto access=inspectAccess(scene,id);
    const auto denial=access.denial?access.denial:ruleDenial(scene,id,inventory);
    result.update({{"target",e.id},{"available",denial==nullptr},{"reason",denial?denial:"ready"},
                   {"distance",access.distance?Json(*access.distance):Json(nullptr)},
                   {"clearance",access.clearance?Json(*access.clearance):Json(nullptr)}});
    Json requirements=Json::object();
    if(!e.rules.requiresItem.empty())
        requirements["item"]={{"id",e.rules.requiresItem},{"owned",inventory.value(e.rules.requiresItem,0)}};
    if(!e.rules.requiresEntity.empty()) {
        const auto dependency=std::ranges::find(scene.entities,e.rules.requiresEntity,&Entity::id);
        requirements["entity"]={{"id",e.rules.requiresEntity},
            {"satisfied",dependency!=scene.entities.end() && opened_[dependency-scene.entities.begin()]}};
    }
    if(e.drop) {
        const auto death=npcs_[e.drop->source].deathTick;
        requirements["spawn"]={{"afterDeath",e.drop->afterDeath},
            {"dueTick",death<0?Json(nullptr):Json(death+e.drop->delayTicks)}};
    }
    result["requirements"]=std::move(requirements);
    if(auto object=objectState(scene,id); !object.is_null()) result["object"]=std::move(object);
    return result;
}

bool colliderOccupiesCharacter(const Collider& box,Vec foot) {
    const auto p=foot-box.center;
    const float dx=std::max(0.f,std::abs(dot(p,box.axes.x))-box.half.x);
    const float dz=std::max(0.f,std::abs(dot(p,box.axes.z))-box.half.z);
    return foot.y+1.72f>box.center.y-box.half.y && foot.y+.14f<box.center.y+box.half.y &&
        std::hypot(dx,dz)<.26f;
}

std::string PlaySession::interact(Scene& scene,const std::string& target) {
    return interact(scene,target,inventory_);
}

std::string PlaySession::interact(Scene& scene,const std::string& target,Json& inventory) {
    const int id=select(scene,target);
    if(id<0 || inspectAccess(scene,id).denial) return target.empty()?"nothing_nearby":"target_unavailable";
    auto& e=scene.entities[id];
    const auto kind=e.interaction;
    const auto& rules=e.rules;
    if(const auto denial=ruleDenial(scene,id,inventory)) return denial;
    const auto consume=[&] {
        if(rules.consumeRequiredItem) inventory[rules.requiresItem]=inventory.at(rules.requiresItem).get<int>()-1;
    };
    switch(e.interaction) {
        case Interaction::door: {
            const bool open=!opened_[id];
            const auto angle=authored_[id].rotation.y+(open?e.swing:0.f);
            e.rotation.y=std::remainder(angle,360.f);
            auto updated=buildColliders(scene);
            // Se a pose final ocupar o personagem, mantém a porta na posição anterior.
            const auto foot=scene.worldPoint(scene.actor,{});
            if(std::ranges::any_of(updated,[&](const Collider& box) {
                return box.entity==id && colliderOccupiesCharacter(box,foot);
            })) {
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
            consume();
            opened_[id]=true;
            complete_=true;
            return "mission_completed";
        }
        case Interaction::item:
        case Interaction::container:
            consume();
            inventory[rules.grantsItem]=inventory.value(rules.grantsItem,0)+1;
            if(kind==Interaction::item) collected_[id]=true;
            else opened_[id]=true;
            return kind==Interaction::item?"item_collected":"container_opened";
        case Interaction::npc: return hitNpc(scene,id);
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

Json PlaySession::objectState(const Scene& scene,std::size_t i) const {
    Json object;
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
    if(status) object={{"state",status},{"solid",e.solid}};
    if(e.npc || e.drop) {
        const auto p=scene.worldPoint(int(i),{});
        const Json pos={p.x,p.y,p.z};
        if(e.npc) {
            const auto& npc=npcs_[i];
            object={{"state",npc.health>0?"alive":"defeated"},{"alive",npc.health>0},
                    {"health",npc.health},{"position",pos},{"waypoint",npc.waypoint},
                    {"deathTick",npc.deathTick>=0?Json(npc.deathTick):Json(nullptr)}};
        } else {
            const auto spawn=drops_[i].spawnTick;
            const auto death=npcs_[e.drop->source].deathTick;
            object["exists"]=spawn>=0;
            object["visible"]=visible(int(i));
            object["position"]=spawn>=0?pos:Json(nullptr);
            object["spawnTick"]=spawn>=0?Json(spawn):Json(nullptr);
            if(spawn<0) object["state"]=death>=0?"scheduled":"pending";
        }
    }
    return object;
}

Json PlaySession::state(const Scene& scene) const {
    auto objects=Json::object();
    for(std::size_t i=0;i<scene.entities.size();++i) {
        if(auto object=objectState(scene,i); !object.is_null())
            objects[scene.entities[i].id]=std::move(object);
    }
    const auto position=scene.worldPoint(scene.actor,{});
    return {{"tick",tick_},{"player",{{"inventory",inventory_},{"position",{position.x,position.y,position.z}}}},
            {"objects",objects},{"complete",complete_}};
}

Json PlaySession::checkpoint(const Scene& scene) const {
    auto objects=Json::object();
    const auto vec=[](Vec v){return Json::array({v.x,v.y,v.z});};
    for(std::size_t i=0;i<scene.entities.size();++i) {
        const auto& e=scene.entities[i];
        if(e.interaction==Interaction::none) continue;
        auto& item=objects[e.id];
        item={{"opened",opened_[i]},{"collected",collected_[i]},
              {"position",vec(e.position)},{"rotation",vec(e.rotation)}};
        if(e.npc) item["npc"]={{"health",npcs_[i].health},{"waypoint",npcs_[i].waypoint},{"deathTick",npcs_[i].deathTick}};
        if(e.drop) item["spawnTick"]=drops_[i].spawnTick;
    }
    return {{"schemaVersion",1},{"tick",tick_},{"complete",complete_},{"supplies",supplies_},{"objects",objects}};
}

void PlaySession::restoreCheckpoint(Scene& scene,const Json& save) {
    if(save.at("schemaVersion")!=1) throw std::runtime_error("unsupported Studio checkpoint schema");
    const auto tick=save.at("tick").get<std::int64_t>();
    const auto supplies=save.at("supplies").get<int>();
    if(tick<0 || tick>1'000'000'000'000LL || supplies<0 || supplies>int(authored_.size()))
        throw std::runtime_error("invalid Studio checkpoint counters");
    const auto vec=[](const Json& row,float limit) {
        if(!row.is_array() || row.size()!=3) throw std::runtime_error("invalid Studio checkpoint vector");
        const auto v=row.get<std::array<float,3>>();
        for(float value:v) if(!std::isfinite(value) || std::abs(value)>limit)
            throw std::runtime_error("Studio checkpoint vector out of range");
        return Vec{v[0],v[1],v[2]};
    };
    restore(scene);
    tick_=tick;
    supplies_=supplies;
    complete_=save.at("complete").get<bool>();
    const auto& objects=save.at("objects");
    for(std::size_t i=0;i<authored_.size();++i) {
        auto& e=scene.entities[i];
        if(e.interaction==Interaction::none) continue;
        const auto& item=objects.at(e.id);
        opened_[i]=item.at("opened").get<bool>();
        collected_[i]=item.at("collected").get<bool>();
        e.position=vec(item.at("position"),1600);
        e.rotation=vec(item.at("rotation"),360);
        if(e.interaction==Interaction::hazard && opened_[i]) {
            e.solid=false;
            e.lightRadius=0;
        }
        if(e.npc) {
            const auto& npc=item.at("npc");
            auto state=NpcState{npc.at("health").get<int>(),npc.at("waypoint").get<std::size_t>(),
                                npc.at("deathTick").get<std::int64_t>()};
            if(state.health<0 || state.health>e.npc->hitPoints ||
               state.waypoint>=std::max<std::size_t>(1,e.npc->patrol.size()) ||
               state.deathTick < -1 || state.deathTick>tick_ ||
               (state.health==0)!=(state.deathTick>=0))
                throw std::runtime_error("invalid Studio NPC checkpoint");
            npcs_[i]=state;
        }
        if(e.drop) {
            const auto spawn=item.at("spawnTick").get<std::int64_t>();
            if(spawn < -1 || spawn>tick_) throw std::runtime_error("invalid Studio drop checkpoint");
            drops_[i].spawnTick=spawn;
        }
    }
    colliders_=buildColliders(scene);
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
    return playMoves(scene,play,Json::parse(input));
}

Json playMoves(Scene& scene,PlaySession& play,const Json& commands) {
    if(!commands.is_array() || commands.empty() || commands.size()>256)
        throw std::runtime_error("playtest script needs between 1 and 256 steps");
    auto steps=Json::array();
    auto checks=Json::array();
    auto checkpoints=Json::object();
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
        } else if(op=="use") {
            const auto target=step.value("target",std::string{});
            result["diagnostic"]=play.explain(scene,target);
            result["event"]=play.interact(scene,target);
            if(result["event"]=="door_obstructed") {
                result["diagnostic"]["reason"]="door_obstructed";
                result["diagnostic"]["available"]=false;
            }
        } else if(op=="inspect") {
            result["diagnostic"]=play.explain(scene,step.at("target").get<std::string>());
        }
        else if(op=="wait") {
            const auto& count=step.at("ticks");
            if(!count.is_number_integer() || count<1 || count>7200-play.tick())
                throw std::runtime_error("replay wait exceeds tick budget");
            play.advance(scene,count.get<int>());
        }
        else if(op=="checkpoint") {
            const auto name=step.at("name").get<std::string>();
            if(name.empty() || checkpoints.contains(name)) throw std::runtime_error("invalid replay checkpoint");
            checkpoints[name]=play.state(scene);
        }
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
        if(step.contains("expectReason")) {
            const auto observed=result.value("diagnostic",Json::object()).value("reason",Json(nullptr));
            const auto& expected=step.at("expectReason");
            const bool ok=observed==expected;
            passed=passed && ok;
            checks.push_back({{"ok",ok},{"expected",expected},{"actual",observed},{"field","diagnostic.reason"}});
        }
        const auto pos=scene.entities[scene.actor].position;
        result["position"]={pos.x,scene.terrain.height(pos.x,pos.z)+pos.y,pos.z};
        result["tick"]=play.tick();
        steps.push_back(std::move(result));
    }
    return {{"ok",passed},{"supplies",play.supplies()},{"complete",play.finished()},{"steps",steps},{"checks",checks},{"checkpoints",checkpoints},{"state",play.state(scene)}};
}
}
