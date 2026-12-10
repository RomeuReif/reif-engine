#include "world.hpp"

#include <algorithm>
#include <stdexcept>

namespace ri {
Json replay(World& world,const Json& document,const std::optional<std::string>& stopAt) {
    if(document.at("schemaVersion")!=1) throw std::runtime_error("unsupported replay schema");
    const auto& steps=document.at("steps");
    if(!steps.is_array() || steps.empty() || steps.size()>512)
        throw std::runtime_error("replay needs 1 to 512 steps");
    const auto initial=world.snapshot();
    auto checks=Json::array();
    auto markers=Json::array();
    auto timeline=Json::object();
    int spent=0;
    bool passed=true,stopped=false;
    for(const auto& input:steps) {
        if(input.contains("sample")) {
            const auto& condition=input.at("sample");
            const auto pointer=Json::json_pointer(condition.at("path").get<std::string>());
            const auto actual=world.snapshot().at(pointer);
            bool ok;
            if(condition.contains("equals")) ok=actual==condition.at("equals");
            else {
                const auto value=actual.get<double>();
                const auto min=condition.value("min",-1.0e30),max=condition.value("max",1.0e30);
                ok=value>=min && value<=max;
            }
            passed&=ok;
            checks.push_back({{"name",condition.at("name")},{"ok",ok},{"value",actual},{"tick",spent}});
        } else if(input.contains("face")) {
            world.setFace(input.at("face"));
        } else if(input.contains("placeEffects")) {
            if(input.at("placeEffects") != true) throw std::runtime_error("placeEffects requires true");
            world.placeEffects();
        } else if(input.contains("ragdoll")) {
            world.toggleRagdoll(readVec(input.at("ragdoll"),12));
        } else if(input.contains("handLayer")) {
            world.handLayer(input.at("handLayer").get<bool>());
        } else if(input.contains("emitDust")) {
            world.emitDust(input.at("emitDust").get<int>());
        } else if(input.contains("create")) {
            world.spawn(parseBody(input.at("create")));
        } else if(input.contains("remove")) {
            world.destroy(world.registry().find(input.at("remove").get<std::string>()));
        } else if(input.contains("contact")) {
            const auto expected=input.at("contact").get<std::string>();
            const auto found=world.contacts();
            const bool ok=std::ranges::any_of(found,[&](const Json& id) { return id==expected; });
            passed&=ok;
            checks.push_back({{"name","character contact"},{"ok",ok},{"expected",expected},
                              {"found",found},{"tick",spent}});
        } else if(input.contains("check")) {
            const auto& check=input.at("check");
            const auto id=check.at("entity").get<std::string>();
            const auto key=world.registry().find(id);
            const auto mode=check.value("mode",std::string("position"));
            const int axis=check.at("axis").get<int>();
            if(axis<0 || axis>2) throw std::runtime_error("check axis must be 0, 1 or 2");
            float actual=world.inspect(key).at("components").at("transform").at("position").at(axis).get<float>();
            if(mode=="delta") actual-=(check.contains("since")?timeline.at(check.at("since").get<std::string>()):initial).at("entities").at(id).at("transform").at("position").at(axis).get<float>();
            else if(mode!="position") throw std::runtime_error("check mode must be position or delta");
            const float min=check.at("min").get<float>(),max=check.at("max").get<float>();
            if(!std::isfinite(min) || !std::isfinite(max) || min>max) throw std::runtime_error("invalid range");
            const bool ok=actual>=min && actual<=max;
            passed&=ok;
            checks.push_back({{"name",check.at("name")},{"ok",ok},{"value",actual},
                              {"range",{min,max}},{"tick",spent}});
        } else if(input.contains("raycast")) {
            const auto& ray=input.at("raycast");
            auto result=world.raycast(readVec(ray.at("from"),2000),readVec(ray.at("to"),2000));
            const auto expected=ray.at("expect").get<std::string>();
            const bool ok=result.value("entity",std::string{})==expected;
            result.update({{"name",ray.at("name")},{"ok",ok},{"expected",expected},{"tick",spent}});
            passed&=ok;
            checks.push_back(std::move(result));
        } else if(input.contains("marker")) {
            auto result=world.snapshot();
            const auto name=input.at("marker").get<std::string>();
            if(timeline.contains(name)) throw std::runtime_error("duplicate replay marker");
            timeline[name]=result;
            result["name"]=name;
            markers.push_back(std::move(result));
            if(stopAt && name==*stopAt) { stopped=true; break; }
        } else {
            const int ticks=input.at("ticks").get<int>();
            if(ticks<1 || ticks>7200-spent) throw std::runtime_error("replay exceeds tick budget");
            const auto move=readVec(input.value("velocity",Json::array({0,0,0})),12);
            if(move.y!=0) throw std::runtime_error("replay velocity is horizontal");
            for(int i=0;i<ticks;++i) {
                if(input.contains("force")) {
                    const auto& command=input.at("force");
                    world.force(world.registry().find(command.at("entity").get<std::string>()),
                                readVec(command.at("newtons"),50000));
                }
                world.step(move);
            }
            spent+=ticks;
        }
    }
    if(stopAt && !stopped) throw std::runtime_error("unknown replay marker "+*stopAt);
    return {{"ok",passed},{"hertz",60},{"checks",checks},{"markers",markers},
            {"initial",initial},{"final",world.snapshot()}};
}
}
