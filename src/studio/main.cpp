#include "studio.hpp"
#ifdef ENGINE_WITH_VIDEO
#include <SDL3/SDL_main.h>
#endif
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using studio::Json;
float coordinate(const char* arg) {
    const std::string text=arg;
    std::size_t used{};
    const auto value=std::stof(text,&used);
    if(used!=text.size() || !std::isfinite(value)) throw std::runtime_error("invalid coordinate");
    return value;
}
void emit(const Json& j) { std::cout<<j.dump(2)<<'\n'; }
int vertexIndex(std::string s,int count) {
    std::size_t n{};
    const auto i=std::stoi(s,&n);
    if(n!=s.size() || i<0 || i>=count) throw std::runtime_error("invalid vertex index");
    return i;
}
}

int main(int argc,char* argv[]) {
    using namespace studio;
    const std::string_view command=argc>1?argv[1]:"";
    try {
        if(command=="capabilities" && argc==2) {
            auto commands=Json::array({"cook-mesh <obj> <rmesh>","inspect <scene>","validate <scene>","pose <scene>",
                "weights <scene> <vertex>","simulate <scene> <script.json>","probe <scene> <x> <z> <dx> <dz>","preview <scene> <patch>","apply <scene> <patch>"});
#ifdef ENGINE_WITH_VIDEO
            commands.push_back("editor <scene>");
            commands.push_back("capture-play <scene> <script.json> <bmp> <first|third>");
            commands.push_back("capture <scene> <bmp> <scene|terrain|rig|weights|sprint|crouch|colliders> [seconds]");
#endif
            emit({{"ok",true},{"schemaVersion",1},{"commands",commands},
                {"operations",{"add","transform","duplicate","remove","sculpt","pose","weight","mesh","reparent","prefab-save","prefab-instance"}}});
            return 0;
        }
        if((command=="preview" || command=="apply") && argc==4) {
            emit(patch(argv[2],argv[3],command=="apply"));
            return 0;
        }
        if(command=="cook-mesh" && argc==4) {
            emit(cookMesh(argv[2],argv[3]));
            return 0;
        }
        if(argc>=3) {
            if(command=="inspect" && argc==3) { emit(inspect(load(argv[2]))); return 0; }
            if(command=="validate" && argc==3) {
                const auto doc=load(argv[2]);
                emit({{"ok",true},{"revision",doc.revision}});
                return 0;
            }
            if(command=="pose" && argc==3) { emit(inspectPose(load(argv[2]).scene)); return 0; }
            if(command=="simulate" && argc==4) {
                auto doc=load(argv[2]);
                PlaySession session(doc.scene);
                const auto result=playMoves(doc.scene,session,std::filesystem::path(argv[3]));
                emit(result);
                return result.at("ok")==true?0:1;
            }
            if(command=="probe" && argc==7) {
                const auto doc=load(argv[2]);
                const auto& terrain=doc.scene.terrain;
                const Vec start{coordinate(argv[3]),0,coordinate(argv[4])};
                const Vec displacement{coordinate(argv[5]),0,coordinate(argv[6])};
                const float limit=terrain.origin+(terrain.n-1)*terrain.step;
                if(start.x<terrain.origin || start.z<terrain.origin || start.x>limit ||
                   start.z>limit || std::hypot(displacement.x,displacement.z)>150)
                    throw std::runtime_error("probe outside the terrain or displacement limit");
                const auto colliders=buildColliders(doc.scene);
                const auto result=moveCharacter(terrain,colliders,start,displacement);
                const auto residual=result-start-displacement;
                emit({{"ok",true},{"colliders",colliders.size()},
                      {"blocked",dot(residual,residual)>1e-6f},
                      {"position",{result.x,terrain.height(result.x,result.z),result.z}}});
                return 0;
            }
            if(command=="weights" && argc==4) {
                const auto doc=load(argv[2]);
                const auto& rig=doc.scene.rig;
                const auto index=vertexIndex(argv[3],int(rig.weights.size()));
                auto weights=Json::array();
                for(const auto& w:rig.weights[index])
                    weights.push_back({{"bone",rig.bones[w.joint].id},{"weight",w.weight}});
                emit({{"ok",true},{"vertex",index},{"weights",weights}});
                return 0;
            }
#ifdef ENGINE_WITH_VIDEO
            if(command=="capture-play" && argc==6) {
                const std::string_view camera=argv[5];
                if(camera!="first" && camera!="third") throw std::runtime_error("choose first or third camera");
                capturePlay(load(argv[2]),argv[3],argv[4],camera=="first");
                emit({{"ok",true},{"file",argv[4]}});
                return 0;
            }
            if(command=="editor" && argc==3) { editor(load(argv[2])); return 0; }
            if(command=="capture" && (argc==5 || argc==6)) {
                float seconds=0;
                if(argc==6) {
                    std::size_t parsed=0;
                    const std::string time=argv[5];
                    seconds=std::stof(time,&parsed);
                    if(parsed!=time.size() || !std::isfinite(seconds) || seconds<0 || seconds>1000)
                        throw std::runtime_error("invalid capture time");
                }
                const auto doc=load(argv[2]);
                capture(doc,argv[3],argv[4],seconds);
                emit({{"ok",true},{"file",argv[3]},{"revision",doc.revision}});
                return 0;
            }
#endif
        }
        throw std::runtime_error("invalid arguments; run studio capabilities");
    } catch(const std::exception& e) {
        const bool conflict=std::string_view(e.what())=="REVISION_CONFLICT";
        emit({{"ok",false},{"code",conflict?"REVISION_CONFLICT":"INVALID_OR_UNAVAILABLE"},{"message",e.what()}});
        return conflict?3:2;
    }
}
