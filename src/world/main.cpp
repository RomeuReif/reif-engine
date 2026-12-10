#include "world.hpp"
#include "multiplayer.hpp"
#include "../network/transport.hpp"
#ifdef ENGINE_WITH_VIDEO
#include "graphics.hpp"
#endif

#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
void emit(const ri::Json& json) { std::cout<<json.dump(2)<<'\n'; }
float number(const char* raw) {
    std::size_t end;
    const std::string value(raw);
    const auto out=std::stof(value,&end);
    if(end!=value.size() || !std::isfinite(out) || std::abs(out)>50000)
        throw std::runtime_error("invalid number");
    return out;
}
ri::Vec vec(char** values) {
    return {number(values[0]),number(values[1]),number(values[2])};
}
}

int main(int argc,char** argv) {
    using namespace ri;
    try {
        const std::string command=argc>1?argv[1]:"";
        if(command=="capabilities" && argc==2) {
            auto commands=Json::array({"list <world>","state <world>","inspect <world> <id>",
                "create <world> <entity.json>","remove <world> <id>",
                "force <world> <id> <fx> <fy> <fz> <ticks>",
                "raycast <world> <x0> <y0> <z0> <x1> <y1> <z1>","replay <world> <replay.json>",
                "profile <world> <replay.json>", "net-replay <world> <ipv4> <port> <player>"});
#ifdef ENGINE_WITH_VIDEO
            commands.push_back("render <world> <bmp> <gpu|cpu|auto> [replay.json [marker]]");
#endif
#ifdef ENGINE_GPU
            commands.push_back("play <world>");
            commands.push_back("benchmark <world> [frames warmup [--require-60]]");
            commands.push_back("net-play <world> <ipv4> <port> <player>");
#endif
            emit({{"ok",true},{"physics","Jolt"},{"hertz",60},{"commands",commands}});
        } else if((command=="create" || command=="remove") && argc==4) {
            emit(editProject(argv[2],command,argv[3]));
        } else if(argc>=3) {
            World world(loadProject(argv[2]));
            if((command=="net-play" || command=="net-replay") && argc==6) {
#ifndef ENGINE_GPU
                if(command=="net-play") throw std::runtime_error("net-play requires ENGINE_GPU");
#endif
                MultiplayerClient client(world,argv[2],argv[3],reif::net::parsePort(argv[4]),argv[5]);
#ifdef ENGINE_GPU
                if(command=="net-play") {
                    playGpu(world,&client);
                    return 0;
                }
#endif
                multiplayerReplay(world,client);
                return 0;
            }
#ifdef ENGINE_WITH_VIDEO
            if(command=="render" && (argc>=5 && argc<=7)) {
                const auto marker=argc==7?std::optional<std::string>(argv[6]):std::nullopt;
                if(argc>=6 && !replay(world,readJson(argv[5]),marker).at("ok").get<bool>())
                    throw std::runtime_error("render replay assertions failed");
                emit(renderFrame(world,argv[3],argv[4]));
                return 0;
            }
#endif
#ifdef ENGINE_GPU
            if(command=="benchmark" && (argc==3 || argc==5 || (argc==6 && std::string_view(argv[5])=="--require-60"))) {
                const auto frames=argc>=5?number(argv[3]):600, warmup=argc>=5?number(argv[4]):120;
                if(std::trunc(frames)!=frames || std::trunc(warmup)!=warmup)
                    throw std::runtime_error("benchmark sample counts must be integers");
                auto result=benchmarkGpu(world,int(frames),int(warmup));
                result["world"]=argv[2];
                emit(result);
                return argc==6 && result.at("acceptance60Fps")!=true?3:0;
            }
            if(command=="play" && argc==3) {
                playGpu(world);
                emit({{"ok",true},{"final",world.snapshot()}});
                return 0;
            }
#endif
            if(command=="list" && argc==3) emit({{"ok",true},{"entities",world.list()}});
            else if(command=="state" && argc==3)
                emit({{"ok",true},{"state",world.snapshot()}});
            else if(command=="inspect" && argc==4)
                emit({{"ok",true},{"entity",world.inspect(world.registry().find(argv[3]))}});
            else if(command=="raycast" && argc==9) {
                auto result=world.raycast(vec(argv+3),vec(argv+6));
                result["ok"]=true;
                emit(result);
            } else if(command=="force" && argc==8) {
                const auto target=world.registry().find(argv[3]);
                const auto force=vec(argv+4);
                const auto ticks=number(argv[7]);
                if(ticks<1 || ticks>3600 || std::trunc(ticks)!=ticks)
                    throw std::runtime_error("force needs an integer tick count in [1, 3600]");
                for(int i=0;i<int(ticks);++i) {
                    world.force(target,force);
                    world.step({});
                }
                emit({{"ok",true},{"result",world.snapshot()}});
            } else if((command=="replay" || command=="profile") && argc==4) {
                auto result=replay(world,readJson(argv[3]));
                if(command=="profile") result["cpuProfile"]=world.profile().inspect();
                emit(result);
                return result.at("ok").get<bool>()?0:1;
            } else throw std::runtime_error("invalid invocation; run world capabilities");
        } else throw std::runtime_error("invalid invocation; run world capabilities");
        return 0;
    } catch(const std::exception& error) {
        emit({{"ok",false},{"error",error.what()}});
        return 2;
    }
}
