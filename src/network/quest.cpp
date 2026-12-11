#include "quest.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_set>

namespace reif::net {
namespace {
using studio::Json;
using studio::Vec;
constexpr auto key="quest_key", rewardItem="quest_reward";

Vec point(const Level& level,const Json& row) {
    return level.point(row.at("position"));
}
}

Quest::Quest(const Level& level):level_(level) {
    const auto& data=level.quest;
    const auto receiver=level.point(data.at("giver")), gate=level.point(data.at("gate")),
               reward=level.point(data.at("reward"));
    const auto& targets=data.at("targets");
    if(!targets.is_array() || targets.empty() || targets.size()>8)
        throw std::runtime_error("quest needs 1 to 8 targets");
    Json locations=Json::object();
    for(std::size_t i=0;i<targets.size();++i)
        locations["infected."+std::to_string(i+1)]={{"position",coordinates(level.point(targets[i]))}};
    definition_={{"npc",{{"position",coordinates(receiver)}}},
                 {"gate",{{"position",coordinates(gate)},{"open",false}}},
                 {"reward",{{"position",coordinates(reward)},{"item",rewardItem}}},
                 {"targets",locations},{"players",Json::object()}};
}

void Quest::seed(Json& save) const { save["quest"]=definition_; }

Json Quest::extractBoundItems(Json& inventory) {
    auto bound=Json::object();
    for(const char* item:{key,rewardItem}) {
        if(!inventory.contains(item)) continue;
        bound[item]=inventory.at(item);
        inventory.erase(item);
    }
    return bound;
}

bool Quest::gateClosed(const Json& state) {
    return state.contains("quest") && state.at("quest").at("gate").at("open")==false;
}

void Quest::addPlayer(Json& save,const std::string& name) const {
    save.at("quest").at("players")[name]={{"quest_state","not_started"},{"defeated",Json::array()},
                                          {"keyDelivered",false},{"rewardTaken",false}};
}

void Quest::validate(const Json& save) const {
    const auto& quest=save.at("quest");
    for(const char* key:{"npc","reward","targets"})
        if(quest.at(key)!=definition_.at(key)) throw std::runtime_error("quest save differs from authored map");
    const auto& gate=quest.at("gate");
    if(gate.at("position")!=definition_.at("gate").at("position") || !gate.at("open").is_boolean())
        throw std::runtime_error("invalid quest gate data");
    const auto& participants=quest.at("players");
    const auto& players=save.at("players");
    if(!participants.is_object() || participants.size()!=players.size())
        throw std::runtime_error("invalid quest participants");
    for(const auto& [name,actor]:players.items()) {
        const auto& q=participants.at(name);
        const auto& progress=q.at("defeated");
        const bool delivered=q.at("keyDelivered").get<bool>(), collected=q.at("rewardTaken").get<bool>();
        std::unordered_set<std::string> seen;
        if(!progress.is_array()) throw std::runtime_error("invalid defeated targets");
        for(const auto& row:progress) {
            const auto id=row.get<std::string>();
            if(!quest.at("targets").contains(id) || !seen.insert(id).second)
                throw std::runtime_error("invalid defeated target");
        }
        const auto state=q.at("quest_state").get<std::string>();
        const bool all=seen.size()==quest.at("targets").size();
        const bool valid=(state=="not_started" && seen.empty() && !delivered && !collected) ||
            (state=="in_progress" && !all && !delivered && !collected) ||
            (state=="ready" && all && !collected) ||
            (state=="completed" && all && delivered && collected && gate.at("open")==true);
        const auto& bag=actor.at("inventory");
        if(!valid || bag.value(rewardItem,0)!=(collected?1:0) || bag.value(key,0)!=(delivered?1:0))
            throw std::runtime_error("invalid quest progression: "+name);
    }
}

Quest::Action Quest::interact(Json& save,const std::string& name,const std::string& target) const {
    auto fail=[](const char* message){return Action{false,false,message};};
    auto done=[](const char* message){return Action{true,true,message};};
    auto& actor=save.at("players").at(name);
    if(actor.at("health")==0) return fail("player is dead");
    auto& quest=save.at("quest");
    auto& q=quest.at("players").at(name);
    auto& state=q.at("quest_state");
    auto& defeated=q.at("defeated");
    const auto& targets=quest.at("targets");
    auto& gate=quest.at("gate");
    auto& inventory=actor.at("inventory");
    const bool open=gate.at("open").get<bool>();
    const auto base=save.at("bases").at("camp").value("level",0);
    const auto from=level_.point(actor.at("position"));
    if(target!="npc" && target!="gate" && target!="reward" && !targets.contains(target))
        return fail("unknown quest target");
    const auto& row=targets.contains(target)?targets.at(target):quest.at(target);
    if(!level_.reachable(from,point(level_,row),1.45f,base,!open && target!="gate"))
        return fail("quest target is out of reach");
    if(target=="npc") {
        if(state=="not_started") {
            state="in_progress";
            return done("quest_started");
        }
        if(state=="in_progress") return fail("more targets required");
        if(q.at("keyDelivered")==true) return Action{true,false,"key_already_delivered"};
        q["keyDelivered"]=true;
        inventory[key]=1;
        return done("key_delivered");
    }
    if(target=="gate") {
        if(inventory.value(key,0)!=1) return fail("quest key required");
        if(open) return Action{true,false,"gate_already_open"};
        gate["open"]=true;
        return done("gate_opened");
    }
    if(target=="reward") {
        if(q.at("rewardTaken")==true) return Action{true,false,"reward_already_taken"};
        if(!open || inventory.value(key,0)!=1 || state!="ready") return fail("quest reward unavailable");
        inventory[rewardItem]=1;
        q["rewardTaken"]=true;
        state="completed";
        return done("quest_completed");
    }
    if(state!="in_progress" && state!="ready") return fail("start the quest first");
    if(std::ranges::any_of(defeated,[&](const Json& row){return row==Json(target);}))
        return fail("target already defeated");
    defeated.push_back(target);
    if(defeated.size()==targets.size()) state="ready";
    return done("target_defeated");
}
}
