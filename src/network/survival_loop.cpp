#include "survival_loop.hpp"
#include "quest.hpp"

#include <algorithm>
#include <stdexcept>

namespace reif::net {
namespace {
using studio::Json;
using studio::Vec;
int bounded(const Json& data,const char* key,int lo,int hi) {
    const auto& value=data.at(key);
    if(!value.is_number_integer() || value<lo || value>hi)
        throw std::runtime_error(std::string("invalid survival setting: ")+key);
    return value.get<int>();
}
float distance(Vec a,Vec b) { return std::hypot(a.x-b.x,a.z-b.z); }
}

SurvivalLoop::SurvivalLoop(const Level& level,const Json& settings)
    : level_(level),stash_(level.point(settings.at("stash"))),infected_(level.point(settings.at("infected"))),
      drainEvery_(bounded(settings,"drainEvery",10,3600)),
      hungerDrain_(bounded(settings,"hungerDrain",1,30)),thirstDrain_(bounded(settings,"thirstDrain",1,30)),
      attackEvery_(bounded(settings,"attackEvery",4,100)),respawnTicks_(bounded(settings,"respawnTicks",8,1200)),
      damage_(bounded(settings,"infectedDamage",1,60)) {}

void SurvivalLoop::seed(Json& state) const {
    state["survival"]={{"tick",0},{"eventNumber",0},{"events",Json::array()},
                       {"stash",{{"position",coordinates(stash_)},{"items",Json::object()}}},
                       {"infected",{{"position",coordinates(infected_)},{"yaw",0},{"attackAfter",0}}}};
    const auto kindPositions=std::array{
        std::pair{"food",level_.loot+Vec{.42f,0,0}},
        std::pair{"water",level_.loot+Vec{-.42f,0,0}}};
    for(const auto& [kind,point]:kindPositions) {
        const auto coord=coordinates(point);
        level_.point(coord);
        state["items"][std::string("loot.")+kind]={{"kind",kind},{"position",coord},{"available",true},
                                                  {"respawnAt",0},{"respawnMs",level_.respawnMs}};
    }
}

void SurvivalLoop::record(Json& state,const std::string& event,const std::string& actor,const Json& details) const {
    auto& profile=state.at("survival");
    auto& events=profile.at("events");
    const auto seq=profile.at("eventNumber").get<std::uint64_t>()+1;
    profile["eventNumber"]=seq;
    if(events.size()==128) events.erase(events.begin());
    events.push_back({{"seq",seq},{"tick",profile.at("tick")},{"type",event},{"player",actor},{"details",details}});
}

void SurvivalLoop::spawn(Json& state,const std::string& name,Vec start,bool respawn) const {
    auto& actor=state["players"][name];
    const auto life=(actor.is_object()?actor.value("life",0):0)+1;
    auto inventory=respawn && state.contains("quest")?Quest::extractBoundItems(actor.at("inventory")):Json::object();
    actor={{"position",coordinates(start)},{"yaw",180},{"health",100},{"hunger",100},{"thirst",100},
           {"life",life},{"respawnAtTick",0},{"inventory",std::move(inventory)}};
    record(state,respawn?"respawn":"spawn",name,{{"life",life}});
}

void SurvivalLoop::collect(Json& state,const std::string& name,const std::string& item) const {
    record(state,"loot_collected",name,{{"item",item},{"kind",state.at("items").at(item).at("kind")}});
}

void SurvivalLoop::damage(Json& state,const std::string& name,int amount,const std::string& cause) const {
    auto& actor=state.at("players").at(name);
    const auto before=actor.at("health").get<int>();
    if(before<=0) return;
    const auto health=std::max(0,before-amount);
    actor["health"]=health;
    if(cause=="infected") record(state,"infected_hit",name,{{"damage",before-health}});
    if(health!=0) return;
    const auto id=name+"."+actor.at("life").dump();
    state.at("bodies")[id]={{"position",actor.at("position")},{"inventory",actor.at("inventory")},{"owner",name}};
    actor["inventory"]=state.contains("quest")?Quest::extractBoundItems(state.at("bodies").at(id).at("inventory")):
        Json::object();
    actor["respawnAtTick"]=state.at("survival").at("tick").get<std::uint64_t>()+respawnTicks_;
    record(state,"death",name,{{"cause",cause},{"body",id}});
}

bool SurvivalLoop::step(Json& state,const std::vector<std::string>& active) const {
    if(active.empty()) return false;
    auto& survival=state.at("survival");
    auto& infected=survival.at("infected");
    const auto tick=survival.at("tick").get<std::uint64_t>()+1;
    survival["tick"]=tick;
    const auto baseLevel=state.at("bases").at("camp").value("level",0);
    const auto position=level_.point(infected.at("position"));
    const bool gateClosed=Quest::gateClosed(state);
    std::string nearest;
    Vec target{};
    float radius=2.35f;
    for(const auto& name:active) {
        auto& actor=state.at("players").at(name);
        if(actor.at("health")==0) continue;
        if(tick%drainEvery_==0) {
            const auto hunger=std::max(0,actor.at("hunger").get<int>()-hungerDrain_);
            const auto thirst=std::max(0,actor.at("thirst").get<int>()-thirstDrain_);
            actor["hunger"]=hunger;
            actor["thirst"]=thirst;
            record(state,"needs",name,{{"hunger",hunger},{"thirst",thirst}});
            if(hunger==0 || thirst==0) damage(state,name,5,"needs");
        }
        if(actor.at("health")==0) continue;
        const auto pos=level_.point(actor.at("position"));
        const auto gap=distance(position,pos);
        if(gap<radius) { radius=gap; target=pos; nearest=name; }
    }
    if(nearest.empty()) return true;
    const Vec direction=studio::unit({target.x-position.x,0,target.z-position.z});
    infected["yaw"]=std::atan2(direction.x,direction.z)*57.2957795f;
    if(radius>.73f) {
        infected["position"]=coordinates(level_.move(position,direction*.10f,baseLevel,gateClosed));
    } else if(tick>=infected.at("attackAfter").get<std::uint64_t>() &&
              level_.reachable(position,target,.86f,baseLevel,gateClosed)) {
        infected["attackAfter"]=tick+attackEvery_;
        damage(state,nearest,damage_,"infected");
    }
    return true;
}

std::optional<std::string> SurvivalLoop::action(Json& state,const std::string& name,const Json& request) const {
    auto& actor=state.at("players").at(name);
    const auto op=request.at("op").get<std::string>();
    const bool alive=actor.at("health").get<int>()>0;
    auto& survival=state.at("survival");
    if(op=="respawn") {
        if(alive) return "player is alive";
        if(survival.at("tick")<actor.at("respawnAtTick")) return "respawn cooldown";
        // The safe insertion point is the eastern spawn, away from the infected lane.
        spawn(state,name,level_.spawns[1],true);
        return {};
    }
    if(!alive) return "player is dead";
    auto& inventory=actor.at("inventory");
    if(op=="consume") {
        const auto kind=request.at("item").get<std::string>();
        if(kind!="food" && kind!="water") return "only food or water can be consumed";
        const auto count=inventory.value(kind,0);
        if(count<1) return "item missing";
        const auto vital=kind=="food"?"hunger":"thirst";
        actor[vital]=std::min(100,actor.at(vital).get<int>()+45);
        inventory[kind]=count-1;
        record(state,"consumed",name,{{"kind",kind},{vital,actor.at(vital)}});
        return {};
    }
    if(op!="stash") return "unknown survival action";
    if(!level_.reachable(level_.point(actor.at("position")),stash_,1.9f,state.at("bases").at("camp").value("level",0),
                         Quest::gateClosed(state)))
        return "stash is out of reach";
    const auto kind=request.at("item").get<std::string>();
    if(kind!="supply" && kind!="food" && kind!="water") return "unknown item kind";
    auto& slots=survival.at("stash").at("items");
    if(!slots.contains(name)) slots[name]=Json::object();
    auto& stored=slots[name];
    const auto direction=request.at("direction").get<std::string>();
    if(direction!="deposit" && direction!="withdraw") return "expected deposit or withdraw";
    auto& from=direction=="deposit"?inventory:stored;
    auto& to=direction=="deposit"?stored:inventory;
    const auto count=from.value(kind,0), destination=to.value(kind,0);
    if(count<1 || destination>=64) return "transfer unavailable";
    from[kind]=count-1;
    to[kind]=destination+1;
    record(state,direction=="deposit"?"stash_deposit":"stash_withdraw",name,{{"kind",kind}});
    return {};
}
}
