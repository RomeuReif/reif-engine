#include "multiplayer.hpp"
#include "../network/transport.hpp"
#ifdef ENGINE_WITH_VIDEO
#include "graphics.hpp"
#endif

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace ri {
namespace {
Transform avatarTransform(const reif::net::Level& level,const Json& state) {
    return {level.point(state.at("position")),studio::euler({0,state.at("yaw").get<float>(),0})};
}

void line(const Json& reply) { std::cout<<reply.dump()<<std::endl; }
}

MultiplayerClient::MultiplayerClient(World& world,const fs::path& map,std::string host,unsigned port,std::string player)
    : world_(world),level_(map),host_(std::move(host)),player_(std::move(player)),port_(port) {
    const auto result=reif::net::request(port_,host_,{{"op","connect"},{"player",player_},{"map",level_.fingerprint}});
    if(!result.at("ok").get<bool>()) throw std::runtime_error(result.at("error").get<std::string>());
    token_=result.at("session").get<std::string>();
    try {
        present(result.at("state"));
    } catch(...) {
        try { reif::net::request(port_,host_,{{"op","disconnect"},{"session",token_}}); } catch(...) {}
        throw;
    }
}

MultiplayerClient::~MultiplayerClient() {
    try { reif::net::request(port_,host_,{{"op","disconnect"},{"session",token_}}); } catch(...) {}
}

Json MultiplayerClient::send(Json message) {
    message["session"]=token_;
    auto result=reif::net::request(port_,host_,message);
    if(result.contains("state")) present(result.at("state"));
    else if(!result.at("ok").get<bool>() && result.value("error",std::string{})=="invalid session")
        throw std::runtime_error("server session ended; reconnect");
    return result;
}

Json MultiplayerClient::state() { return send({{"op","state"}}); }
Json MultiplayerClient::input(Vec direction,bool sprint) {
    return send({{"op","input"},{"axes",{direction.x,direction.z}},{"sprint",sprint},{"sequence",++sequence_}});
}
Json MultiplayerClient::collect(const std::string& item) { return send({{"op","collect"},{"item",item}}); }
Json MultiplayerClient::stash(const std::string& direction,const std::string& item) {
    return send({{"op","stash"},{"direction",direction},{"item",item}});
}
Json MultiplayerClient::consume(const std::string& item) { return send({{"op","consume"},{"item",item}}); }
Json MultiplayerClient::respawn() { return send({{"op","respawn"}}); }
Json MultiplayerClient::collectNearby() {
    if(!snapshot_.contains("survival")) return collect();
    const auto own=level_.point(snapshot_.at("players").at(player_).at("position"));
    float best=2.f;
    std::string closest;
    for(const auto& [name,item]:snapshot_.at("items").items()) {
        if(!item.at("available").get<bool>()) continue;
        const auto d=level_.point(item.at("position"))-own;
        const auto gap=std::sqrt(dot(d,d));
        if(gap<best) { best=gap; closest=name; }
    }
    if(closest.empty()) return {{"ok",false},{"error","Nenhum suprimento por perto"}};
    return collect(closest);
}
Json MultiplayerClient::fortify() { return send({{"op","build"},{"base","camp"}}); }

void MultiplayerClient::present(const Json& state) {
    const auto& network=state.at("multiplayer");
    const auto& online=network.at("online");
    const auto tick=network.at("tick").get<std::uint64_t>();
    const auto elapsed=std::min<std::uint64_t>(tick-priorTick_,4)*.05f;
    priorTick_=tick;
    snapshot_=state;
    objects_.clear();
    std::erase_if(animators_,[&](const auto& entry){return entry.first!="@infected" && !online.contains(entry.first);});
    const auto feet=[&](float x,float z)->std::optional<float>{return world_.scene().terrain.height(x,z);};
    const auto& players=state.at("players");
    for(const auto& [name,status]:online.items()) {
        const auto& player=players.at(name);
        const auto transform=avatarTransform(level_,player);
        const float speed=status.at("moving").get<bool>()?3.f:0.f;
        if(name==player_) {
            world_.replicateActor(transform,speed,elapsed,player.at("health")!=0);
        } else if(player.at("health")!=0) {
            auto& animation=animators_[name];
            animation.step(world_.scene(),transform,speed,elapsed,feet);
            auto mesh=world_.scene().rig.mesh;
            mesh.vertices=animation.skin().vertices;
            for(auto& face:mesh.faces) {
                face.color.g=std::min(255,face.color.g+46);
                face.color.b=std::min(255,face.color.b+84);
            }
            objects_.push_back({"avatar/"+name,transform,std::move(mesh),{},{}});
        }
    }
    for(const auto& [id,item]:state.at("items").items()) {
        if(!item.at("available").get<bool>()) continue;
        const auto point=level_.point(item.at("position"));
        const auto kind=item.at("kind");
        const auto color=kind=="food"?studio::Color{235,154,64}:
            kind=="water"?studio::Color{79,170,245}:studio::Color{72,230,127};
        const auto half=kind=="supply"?Vec{.33f,.23f,.27f}:Vec{.14f,.15f,.14f};
        objects_.push_back({"loot/"+id,{point+Vec{0,half.y,0},studio::euler({0,25,0})},{},half,color});
    }
    if(state.contains("survival")) {
        const auto& survival=state.at("survival");
        const auto& infected=survival.at("infected");
        auto transform=avatarTransform(level_,infected);
        auto& zombie=animators_["@infected"];
        zombie.step(world_.scene(),transform,2.f,elapsed,feet);
        auto mesh=world_.scene().rig.mesh;
        mesh.vertices=zombie.skin().vertices;
        for(auto& face:mesh.faces) face.color={face.color.r*2/3,std::min(255,face.color.g+40),face.color.b*2/3};
        objects_.push_back({"infected/0",transform,std::move(mesh),{},{}});
        const auto storage=level_.point(survival.at("stash").at("position"));
        objects_.push_back({"stash",{storage+Vec{0,.31f,0},{}},{},{.43f,.31f,.34f},{95,145,181}});
        for(const auto& [id,body]:state.at("bodies").items()) {
            const auto point=level_.point(body.at("position"));
            auto fallen=world_.scene().rig.mesh;
            objects_.push_back({"corpse/"+id,{point+Vec{0,.16f,0},studio::euler({85,0,0})},
                                std::move(fallen),{},{}});
        }
    }
    const auto& camp=state.at("bases").at("camp");
    const auto point=level_.point(camp.at("position"));
    const bool done=camp.at("level")!=0;
    objects_.push_back({"base/camp",{point+Vec{0,.10f,0},{}},{},{1.1f,.10f,.39f},{115,81,55}});
    if(done) {
        const auto wall=level_.baseWall();
        objects_.push_back({"base/camp/wall",{wall.center,wall.axes},{},wall.half,{164,107,61}});
        for(float x:{-.89f,.89f})
            objects_.push_back({"base/camp/post",{point+Vec{x,.78f,0},{}},{},
                                {.11f,.78f,.22f},{94,61,35}});
    }
}

void multiplayerReplay(World& world,MultiplayerClient& client) {
    line({{"ok",true},{"player",client.player()},{"state",client.snapshot()}});
    std::string request;
    while(std::getline(std::cin,request)) {
        try {
            const auto step=Json::parse(request);
            const auto op=step.at("op").get<std::string>();
            if(op=="quit") { line({{"ok",true}}); return; }
            if(op=="state") line(client.state());
            else if(op=="collect") line(client.collect(step.value("item",std::string("loot.0"))));
            else if(op=="consume") line(client.consume(step.at("item").get<std::string>()));
            else if(op=="stash") line(client.stash(step.at("direction").get<std::string>(),step.at("item").get<std::string>()));
            else if(op=="respawn") line(client.respawn());
            else if(op=="build") line(client.fortify());
            else if(op=="input") {
                const auto& axes=step.at("axes");
                if(!axes.is_array() || axes.size()!=2) throw std::runtime_error("expected input axes [x,z]");
                line(client.input({axes.at(0).get<float>(),0,axes.at(1).get<float>()},step.value("sprint",false)));
            } else if(op=="capture") {
#ifdef ENGINE_WITH_VIDEO
                const auto view=renderFrame(world,step.at("output").get<std::string>(),
                    step.value("backend",std::string("auto")),&client.objects());
                line({{"ok",true},{"state",client.snapshot()},{"render",view}});
#else
                throw std::runtime_error("capture requires ENGINE_VIDEO");
#endif
            } else throw std::runtime_error("unknown replay command");
        } catch(const std::exception& error) {
            line({{"ok",false},{"error",error.what()}});
        }
    }
}
}
