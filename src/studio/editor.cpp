#include "render.hpp"
#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace studio {
namespace {

using Window=std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)>;
using Renderer=std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)>;
using Surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;

void require(bool ok) { if(!ok) throw std::runtime_error(SDL_GetError()); }
Json jsonVector(Vec p) { return Json::array({p.x,p.y,p.z}); }
float angle(float d) {
    if(d>180) return d-360;
    if(d< -180) return d+360;
    return d;
}

bool viewHit(float x,float y) {
    return x>=viewX && x<viewX+viewWidth && y>=viewY && y<viewY+viewHeight;
}

class Workspace {
public:
    explicit Workspace(Document d): doc(std::move(d)) {
        view.entity=doc.scene.actor;
        if(doc.scene.id=="posto-florestal-05") {
            const auto p=doc.scene.entities[doc.scene.actor].position;
            view.focusX=p.x;
            view.focusZ=p.z-2;
            view.distance=9.0f;
        }
    }
    Document doc;
    ViewState view;

    void togglePlaytest() {
        auto& actor=doc.scene.entities[doc.scene.actor];
        if(view.playtest) {
            session_->restore(doc.scene);
            session_.reset();
            view=editCamera_;
            view.status="EDICAO RESTAURADA";
            return;
        }
        editCamera_=view;
        view.mode=0;
        view.playtest=true;
        view.animated=false;
        view.distance=5.4f;
        view.lift=.34f;
        view.orbit=(actor.rotation.y-180.f)*(std::numbers::pi_v<float>/180.f);
        view.focusX=actor.position.x;
        view.focusZ=actor.position.z;
        session_.emplace(doc.scene);
        tickProgress_=0;
        actor.position.y=0;
        view.session=&*session_;
        view.firstPerson=false;
        view.status="WASD MOVER | F5 VOLTAR AO EDITOR";
    }

    bool advancePlaytest(float dt) {
        tickProgress_+=dt*PlaySession::tickRate;
        const int ticks=int(tickProgress_);
        tickProgress_-=ticks;
        return session_->advance(doc.scene,ticks);
    }

    void walk(const bool* keys,float dt) {
        auto& actor=doc.scene.entities[doc.scene.actor];
        const float longitudinal=float(keys[SDL_SCANCODE_W])-float(keys[SDL_SCANCODE_S]);
        const float lateral=float(keys[SDL_SCANCODE_D])-float(keys[SDL_SCANCODE_A]);
        const Vec forward{-std::sin(view.orbit),0,-std::cos(view.orbit)};
        const Vec right{-forward.z,0,forward.x};
        const auto direction=unit(forward*longitudinal+right*lateral);
        view.animated=dot(direction,direction)>0;
        const auto mod=SDL_GetModState();
        view.motion=(mod&SDL_KMOD_CTRL)?2:(view.animated && (mod&SDL_KMOD_SHIFT))?1:0;
        if(!view.animated) return;
        actor.rotation.y=std::atan2(direction.x,direction.z)*57.2957795f;
        const float speed=view.motion==2?1.5f:view.motion==1?5.4f:3.f;
        session_->motion(doc.scene,direction*(dt*speed),view.motion==2);
        const auto next=actor.position;
        view.focusX=next.x;
        view.focusZ=next.z;
    }

    void endDrag(bool commit) {
        if(view.movingAxis<0) return;
        auto& entity=doc.scene.entities[view.entity];
        const auto target=entity.position;
        const auto rotation=entity.rotation;
        const auto scale=entity.scale;
        entity.position=dragOrigin_;
        entity.rotation=dragRotation_;
        entity.scale=dragSize_;
        view.movingAxis=-1;
        if(commit && (dot(target-dragOrigin_,target-dragOrigin_)>1e-7f ||
            dot(rotation-dragRotation_,rotation-dragRotation_)>1e-7f || scale!=dragSize_))
            edit({{"op","transform"},{"entity",entity.id},{"position",jsonVector(target)},
                  {"rotation",jsonVector(rotation)},{"scale",scale}});
    }

    void drag(float x,float y) {
        if(view.movingAxis<0) return;
        const auto delta=Vec{x,y,0}-dragMouse_;
        auto& entity=doc.scene.entities[view.entity];
        const bool snapping=view.snap || bool(SDL_GetModState()&SDL_KMOD_SHIFT);
        const auto quantize=[&](float value,float step) {
            return snapping ? std::round(value/step)*step : value;
        };
        const auto motion=dot(delta,dragScreen_);
        if(view.gizmoMode==1) {
            const auto turn=axes[view.movingAxis]*quantize(motion,15.f);
            const auto target=dragRotation_+turn;
            entity.rotation={angle(target.x),angle(target.y),angle(target.z)};
        } else if(view.gizmoMode==2) {
            entity.scale=std::clamp(dragSize_+quantize(motion*.01f,.1f),.1f,12.f);
        } else {
            const auto position=dragOrigin_+axes[view.movingAxis]*quantize(motion*dragScale_,.25f);
            const auto& t=doc.scene.terrain;
            const auto end=t.origin+(t.n-1)*t.step;
            entity.position={std::clamp(position.x,t.origin,end),
                std::clamp(position.y,-1500.f,1500.f),std::clamp(position.z,t.origin,end)};
        }
    }

    void mode(int tab) {
        if(tab==view.mode) return;
        view.mode=tab;
        view.listOffset=0;
        reveal();
        view.status.clear();
    }

    void reveal() {
        const auto order=doc.scene.hierarchy();
        const int selected=view.mode<2?int(std::ranges::find(order,view.entity)-order.begin()):view.bone;
        if(selected<view.listOffset) view.listOffset=selected;
        if(selected>=view.listOffset+21) view.listOffset=selected-20;
    }

    void edit(const Json& operation) {
        auto data=doc.data;
        mutate(data,doc.scene,operation);
        auto result=parse(data,doc.path.parent_path());
        if(data==doc.data) return;
        push(undo_,std::move(doc.data));
        redo_.clear();
        doc.data=std::move(data);
        doc.scene=std::move(result);
        view.entity=std::min(view.entity,int(doc.scene.entities.size())-1);
        reveal();
        view.status="ALTERACAO LOCAL";
    }

    void history(bool forward) {
        auto& source=forward?redo_:undo_;
        auto& dest=forward?undo_:redo_;
        if(source.empty()) return;
        auto result=parse(source.back(),doc.path.parent_path());
        push(dest,std::move(doc.data));
        doc.data=std::move(source.back());
        doc.scene=std::move(result);
        source.pop_back();
        view.entity=std::min(view.entity,int(doc.scene.entities.size())-1);
        reveal();
        view.status=forward?"REAPLICADO":"DESFEITO";
    }

    void viewportClick(float x,float y,bool shift,const Viewport& viewport) {
        const Camera camera(doc.scene,view);
        x-=viewX;
        y-=viewY;
        if(view.mode==0) {
            const auto g=projectGizmo(camera,doc.scene.worldPoint(view.entity,{0,.22f,0}));
            float best=10.f*10.f;
            if(g.start.z>=.16f) for(int i=0;i<3;++i) {
                const auto end=g.tips[i];
                Vec axis{end.x-g.start.x,end.y-g.start.y,0};
                const auto len2=dot(axis,axis);
                if(end.z<.16f || len2<36.f) continue;
                const Vec delta{x-g.start.x,y-g.start.y,0};
                const auto portion=dot(delta,axis)/len2;
                if(portion<.22f || portion>1.14f) continue;
                const auto diff=delta-axis*portion;
                if(dot(diff,diff)>=best) continue;
                best=dot(diff,diff);
                view.movingAxis=i;
                dragOrigin_=doc.scene.entities[view.entity].position;
                dragRotation_=doc.scene.entities[view.entity].rotation;
                dragSize_=doc.scene.entities[view.entity].scale;
                dragMouse_={x+viewX,y+viewY,0};
                dragScreen_=unit(axis);
                dragScale_=g.size/std::sqrt(len2);
            }
            if(view.movingAxis>=0) return;
            const auto id=viewport.entityAt(x,y);
            if(id>=0 && id<int(doc.scene.entities.size())) {
                view.entity=id;
                reveal();
                view.status="OBJETO SELECIONADO";
            }
        } else if(view.mode==1) {
            auto& t=doc.scene.terrain;
            const auto ray=camera.ray(x,y);
            for(float depth=.18f;depth<180;depth+=.14f) {
                const auto p=camera.position+ray*depth;
                const auto gx=(p.x-t.origin)/t.step;
                const auto gz=(p.z-t.origin)/t.step;
                if(gx<0 || gz<0 || gx>t.n-1 || gz>t.n-1) continue;
                if(p.y>t.height(p.x,p.z)) continue;
                edit({{"op","sculpt"},{"x",int(std::round(gx))},{"z",int(std::round(gz))},
                      {"radius",2},{"delta",shift?-.24f:.24f}});
                return;
            }
            view.status="TERRENO FORA DA MIRA";
        } else if(view.mode>=2) {
            const auto pose=skin(doc.scene.rig,previewPose(doc.scene,view));
            const auto& points=view.mode==2?pose.joints:pose.vertices;
            int nearest=-1;
            float best=28.f*28.f;
            for(int i=0;i<int(points.size());++i) {
                const auto p=camera.project(doc.scene.worldPoint(doc.scene.actor,points[i]));
                if(p.z<.16f || (view.mode==3 && !viewport.visible(p))) continue;
                const auto distance=(x-p.x)*(x-p.x)+(y-p.y)*(y-p.y);
                if(distance<best) { nearest=i; best=distance; }
            }
            if(view.mode==2 && nearest>=0) { view.bone=nearest; reveal(); }
            if(view.mode==3) view.vertex=nearest;
        }
    }

    void key(SDL_Scancode code,SDL_Keymod mod,bool repeat) {
        if(view.movingAxis>=0) {
            if(code==SDL_SCANCODE_ESCAPE) endDrag(false);
            return;
        }
        if(view.assetPicker) {
            if(code==SDL_SCANCODE_ESCAPE || code==SDL_SCANCODE_I) {
                if(!repeat) view.assetPicker=false;
            } else if(!view.assets.empty()) {
                if(code==SDL_SCANCODE_UP) view.assetSelection=std::max(0,view.assetSelection-1);
                if(code==SDL_SCANCODE_DOWN) view.assetSelection=std::min(int(view.assets.size())-1,view.assetSelection+1);
                if(code==SDL_SCANCODE_RETURN && !repeat) {
                    const auto asset=view.assets[view.assetSelection];
                    const auto name=fs::path(asset).stem().string();
                    auto id=name+".new";
                    int suffix=2;
                    while(std::ranges::find(doc.scene.entities,id,&Entity::id)!=doc.scene.entities.end())
                        id=name+".new"+std::to_string(suffix++);
                    const auto& terrain=doc.scene.terrain;
                    const auto upper=terrain.origin+(terrain.n-1)*terrain.step;
                    edit({{"op","add"},{"id",id},{"label",name},{"asset",asset},
                          {"position",{std::clamp(view.focusX+1.f,terrain.origin,upper),0,
                                       std::clamp(view.focusZ,terrain.origin,upper)}}});
                    view.assetPicker=false;
                    view.entity=int(doc.scene.entities.size())-1;
                    reveal();
                }
            }
            return;
        }
        if(code==SDL_SCANCODE_I && !repeat && view.mode==0 && !view.playtest) {
            view.assets.clear();
            const auto folder=doc.path.has_parent_path()?doc.path.parent_path():fs::path(".");
            for(const auto& file:fs::directory_iterator(folder))
                if(file.is_regular_file() && (file.path().extension()==".obj" || file.path().extension()==".rmesh"))
                    view.assets.push_back(file.path().filename().string());
            std::ranges::sort(view.assets);
            view.assetSelection=0;
            view.assetPicker=true;
            return;
        }
        if(code==SDL_SCANCODE_F5 && !repeat) { togglePlaytest(); return; }
        if(view.playtest) {
            if(!repeat && code==SDL_SCANCODE_C) {
                view.firstPerson=!view.firstPerson;
                view.lift=view.firstPerson?.06f:.34f;
            }
            if(!repeat && code==SDL_SCANCODE_E) {
                const auto event=session_->interact(doc.scene);
                if(event=="door_opened") view.status="PORTA ABERTA";
                else if(event=="door_closed") view.status="PORTA FECHADA";
                else if(event=="door_obstructed") view.status="SAIA DO VAO DA PORTA";
                else if(event=="supply_collected") view.status="SUPRIMENTO COLETADO";
                else if(event=="radio_needs_supply") view.status="RECUPERE A CAIXA DO POSTO";
                else if(event=="mission_completed") view.status="RESGATE CONFIRMADO";
                else if(event=="requires_item") view.status="ITEM NECESSARIO NO INVENTARIO";
                else if(event=="requires_entity") view.status="OBJETIVO ANTERIOR PENDENTE";
                else if(event=="item_collected") view.status="ITEM COLETADO";
                else if(event=="container_opened") view.status="CONTEUDO COLETADO";
                else if(event=="container_already_open") view.status="RECIPIENTE JA ABERTO";
                else if(event=="npc_hit") view.status="ALVO ATINGIDO";
                else if(event=="npc_defeated") view.status="ALVO DERROTADO";
                else if(event=="hazard_extinguished") view.status="FOGO APAGADO";
                else if(event=="mission_already_completed") view.status="RESGATE JA CONFIRMADO";
                else view.status="SEM INTERACAO PROXIMA";
            }
            if(!repeat && code==SDL_SCANCODE_ESCAPE) togglePlaytest();
            return;
        }
        if(!repeat && code==SDL_SCANCODE_V) view.showColliders=!view.showColliders;
        const bool shift=bool(mod&SDL_KMOD_SHIFT);
        if(mod&SDL_KMOD_CTRL) {
            if(repeat) return;
            if(code==SDL_SCANCODE_S) {
                doc.revision=save(doc.path,doc.data,doc.revision);
                view.status="CENA SALVA";
            } else if(code==SDL_SCANCODE_P && view.mode==0) {
                const auto entity=doc.scene.entities[view.entity];
                if(shift) {
                    edit({{"op","prefab-save"},{"entity",entity.id},{"prefab",entity.id}});
                    view.status="PREFAB CRIADO";
                } else {
                    const auto library=doc.data.value("prefabs",Json::object());
                    if(library.empty()) throw std::runtime_error("crie um prefab com Ctrl+Shift+P");
                    const auto name=library.contains(entity.id)?entity.id:
                        doc.data.at("entities").at(view.entity).value("prefab",library.begin().key());
                    int suffix=1;
                    std::string id;
                    do { id=name+".instance"+std::to_string(suffix++); }
                    while(std::ranges::find(doc.scene.entities,id,&Entity::id)!=doc.scene.entities.end());
                    auto position=entity.position;
                    const auto& terrain=doc.scene.terrain;
                    position.x=std::min(position.x+.7f,terrain.origin+(terrain.n-1)*terrain.step);
                    edit({{"op","prefab-instance"},{"prefab",name},{"id",id},{"position",jsonVector(position)}});
                    view.entity=int(doc.scene.entities.size())-1;
                    reveal();
                    view.status="PREFAB INSTANCIADO";
                }
            } else if(code==SDL_SCANCODE_Z) history(false);
            else if(code==SDL_SCANCODE_Y) history(true);
            else if(code==SDL_SCANCODE_D && view.mode==0) {
                const auto e=doc.scene.entities[view.entity];
                int suffix=2;
                auto id=e.id+".copy";
                while(std::ranges::find(doc.scene.entities,id,&Entity::id)!=doc.scene.entities.end())
                    id=e.id+".copy"+std::to_string(suffix++);
                auto pos=e.position;
                const auto& t=doc.scene.terrain;
                pos.x=std::min(pos.x+.6f,t.origin+(t.n-1)*t.step);
                edit({{"op","duplicate"},{"entity",e.id},{"id",id},
                      {"label",e.label+" copia"},{"position",jsonVector(pos)}});
                view.entity=int(doc.scene.entities.size())-1;
                reveal();
            }
            return;
        }
        if(!repeat && view.mode==0) {
            if(code==SDL_SCANCODE_G || code==SDL_SCANCODE_R || code==SDL_SCANCODE_T) {
                endDrag(false);
                view.gizmoMode=code==SDL_SCANCODE_G?0:code==SDL_SCANCODE_R?1:2;
            }
            if(code==SDL_SCANCODE_N) view.snap=!view.snap;
            if(code==SDL_SCANCODE_H && shift) {
                parentTarget_=doc.scene.entities[view.entity].id;
                view.status="PAI MARCADO | SELECIONE FILHO E APERTE H";
            } else if(code==SDL_SCANCODE_H && !parentTarget_.empty()) {
                edit({{"op","reparent"},{"entity",doc.scene.entities[view.entity].id},{"parent",parentTarget_}});
            } else if(code==SDL_SCANCODE_J) {
                edit({{"op","reparent"},{"entity",doc.scene.entities[view.entity].id},{"parent",nullptr}});
            }
        }
        if(code>=SDL_SCANCODE_1 && code<=SDL_SCANCODE_4) {
            mode(code-SDL_SCANCODE_1);
            return;
        }
        if(code==SDL_SCANCODE_SPACE && !repeat) {
            view.animated=!view.animated; view.time=0;
            view.status=view.animated?"CAMINHADA":"POSE ESTATICA";
        }
        if(code==SDL_SCANCODE_M && !repeat) view.skeleton=!view.skeleton;
        if(code==SDL_SCANCODE_F && !repeat) {
            const auto p=doc.scene.entities[view.entity].position;
            view.focusX=p.x; view.focusZ=p.z;
        }
        if(code==SDL_SCANCODE_DELETE && view.mode==0 && !repeat) {
            edit({{"op","remove"},{"entity",doc.scene.entities[view.entity].id}});
            return;
        }
        const int increment=(code==SDL_SCANCODE_EQUALS)-(code==SDL_SCANCODE_MINUS);
        const int dx=(code==SDL_SCANCODE_RIGHT)-(code==SDL_SCANCODE_LEFT);
        const int dz=(code==SDL_SCANCODE_UP)-(code==SDL_SCANCODE_DOWN);
        const int dy=(code==SDL_SCANCODE_PAGEUP)-(code==SDL_SCANCODE_PAGEDOWN);
        const int yaw=(code==SDL_SCANCODE_E)-(code==SDL_SCANCODE_Q);
        if(view.mode==0 && (dx || dy || dz || yaw || increment)) {
            const auto& e=doc.scene.entities[view.entity];
            const auto k=shift?.10f:.35f;
            auto rotation=e.rotation;
            rotation.y=angle(rotation.y+yaw*8);
            edit({{"op","transform"},{"entity",e.id},
                  {"position",jsonVector(e.position+Vec{dx*k,dy*k,-dz*k})},
                  {"rotation",jsonVector(rotation)},
                  {"scale",std::clamp(e.scale+increment*.05f,.1f,12.f)}});
        } else if(view.mode==2 && (dx || dz || yaw || code==SDL_SCANCODE_R)) {
            auto p=doc.scene.pose[view.bone];
            const auto k=shift?1.f:5.f;
            p=code==SDL_SCANCODE_R?Vec{}:
                Vec{angle(p.x+dz*k),angle(p.y+yaw*k),angle(p.z+dx*k)};
            edit({{"op","pose"},{"bone",doc.scene.rig.bones[view.bone].id},
                  {"rotation",jsonVector(p)}});
        } else if(view.mode==3 && increment && view.vertex>=0) {
            changeWeight(increment);
        }
    }
private:
    std::vector<Json> undo_,redo_;
    std::optional<PlaySession> session_;
    float tickProgress_=0;
    std::string parentTarget_;
    Vec dragOrigin_,dragRotation_,dragMouse_,dragScreen_;
    float dragSize_{};
    float dragScale_{};
    ViewState editCamera_;

    static void push(std::vector<Json>& stack,Json data) {
        if(stack.size()==48) stack.erase(stack.begin());
        stack.push_back(std::move(data));
    }

    void changeWeight(int direction) {
        auto row=doc.scene.rig.weights[view.vertex];
        auto selected=std::ranges::find(row,view.bone,&Influence::joint);
        if(selected==row.end()) {
            if(direction<0) return;
            if(row.size()==4) {
                view.status="MAX 4 PESOS; REDUZA UM PRIMEIRO";
                return;
            }
            row.push_back({view.bone,0});
            selected=std::prev(row.end());
        }
        auto other=row.end();
        for(auto it=row.begin();it!=row.end();++it)
            if(it!=selected && (other==row.end() || it->weight>other->weight)) other=it;
        if(other==row.end()) {
            if(direction>0) return;
            const int parent=doc.scene.rig.bones[view.bone].parent;
            const int fallback=parent>=0?parent:(doc.scene.rig.bones.size()>1?1:-1);
            if(fallback<0) return;
            row.push_back({fallback,0});
            selected=row.begin();
            other=std::prev(row.end());
        }
        const float delta=direction>0?std::min(.05f,other->weight):-std::min(.05f,selected->weight);
        selected->weight+=delta;
        other->weight-=delta;
        auto weights=Json::array();
        for(const auto w:row) if(w.weight>=.000001f)
            weights.push_back({{"bone",doc.scene.rig.bones[w.joint].id},{"weight",w.weight}});
        edit({{"op","weight"},{"vertex",view.vertex},{"weights",weights}});
    }
};

void frame(SDL_Renderer* renderer,Viewport& viewport,const Document& doc,const ViewState& view) {
    viewport.draw(doc,view);
    require(SDL_RenderPresent(renderer));
}

}

static void saveFrame(const Document& doc,const ViewState& view,const fs::path& image) {
    const Surface surface(SDL_CreateSurface(windowWidth,windowHeight,SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface);
    require(bool(surface));
    const Renderer renderer(SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
    require(bool(renderer));
    Viewport viewport(renderer.get());
    frame(renderer.get(),viewport,doc,view);
    require(SDL_SaveBMP(surface.get(),image.string().c_str()));
}

void capture(const Document& doc,const fs::path& image,const std::string& mode,float seconds) {
    ViewState view;
    view.entity=doc.scene.actor;
    if(doc.scene.id=="posto-florestal-05") {
        view.focusX=doc.scene.entities[doc.scene.actor].position.x;
        view.focusZ=-2.4f;
        view.distance=9.f;
    }
    if(mode=="runtime") {
        view.focusX=doc.scene.entities[doc.scene.actor].position.x;
        view.focusZ=doc.scene.entities[doc.scene.actor].position.z;
        view.distance=7;
    } else if(mode=="colliders") view.showColliders=true;
    else if(mode=="terrain") { view.mode=1; view.distance=26; view.lift=.78f; }
    else if(mode=="rig" || mode=="weights" || mode=="sprint" || mode=="crouch") {
        view.mode=mode=="weights"?3:2;
        view.motion=mode=="sprint"?1:mode=="crouch"?2:0;
        view.distance=5.0f;
        view.lift=.20f;
        const auto bone=std::ranges::find(doc.scene.rig.bones,std::string("forearm.L"),&Bone::id);
        if(bone!=doc.scene.rig.bones.end()) view.bone=int(bone-doc.scene.rig.bones.begin());
    } else if(mode!="scene") throw std::runtime_error("unknown capture mode");
    view.animated=seconds!=0 || view.motion!=0;
    view.time=seconds;

    saveFrame(doc,view,image);
}

void captureSession(const Document& doc,const PlaySession& session,const fs::path& image,bool firstPerson) {
    const auto& actor=doc.scene.entities[doc.scene.actor];
    ViewState view;
    view.entity=doc.scene.actor;
    view.playtest=true;
    view.session=&session;
    view.firstPerson=firstPerson;
    view.focusX=actor.position.x;
    view.focusZ=actor.position.z;
    view.distance=4.3f;
    view.orbit=(actor.rotation.y-180.f)*(std::numbers::pi_v<float>/180.f);
    view.lift=firstPerson?.11f:.28f;
    saveFrame(doc,view,image);
}

void capturePlay(Document doc,const fs::path& script,const fs::path& image,bool firstPerson) {
    PlaySession session(doc.scene);
    playMoves(doc.scene,session,script);
    captureSession(doc,session,image,firstPerson);
}

void editor(Document doc) {
    require(SDL_Init(SDL_INIT_VIDEO));
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    SDL_Window* rawWindow=nullptr;
    SDL_Renderer* rawRenderer=nullptr;
    require(SDL_CreateWindowAndRenderer("Linha do Vale | Engine Studio",windowWidth,windowHeight,
                                       SDL_WINDOW_RESIZABLE,&rawWindow,&rawRenderer));
    const Window window(rawWindow,SDL_DestroyWindow);
    const Renderer renderer(rawRenderer,SDL_DestroyRenderer);
    require(SDL_SetRenderLogicalPresentation(renderer.get(),windowWidth,windowHeight,
                                             SDL_LOGICAL_PRESENTATION_LETTERBOX));
    Viewport viewport(renderer.get());
    Workspace work(std::move(doc));
    bool orbiting=false, mouseLocked=false;
    bool dirty=true;
    using Clock=std::chrono::steady_clock;
    auto previous=Clock::now();
    for(;;) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            SDL_ConvertEventToRenderCoordinates(renderer.get(),&e);
            if(e.type==SDL_EVENT_QUIT ||
                (e.type==SDL_EVENT_KEY_DOWN && e.key.scancode==SDL_SCANCODE_ESCAPE && !work.view.assetPicker && work.view.movingAxis<0 && !work.view.playtest)) return;
            dirty=true;
            try {
                if(e.type==SDL_EVENT_KEY_DOWN) work.key(e.key.scancode,e.key.mod,e.key.repeat);
                if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    const auto x=e.button.x,y=e.button.y;
                    if(e.button.button==SDL_BUTTON_RIGHT && viewHit(x,y) && work.view.movingAxis<0) {
                        orbiting=true;
                    }
                    if(e.button.button==SDL_BUTTON_LEFT && !work.view.assetPicker && work.view.movingAxis<0) {
                        if(y>=43 && y<71 && x>=548 && x<983) {
                            const auto action=int(x-548)/87;
                            if(action==3) work.togglePlaytest();
                            if(!work.view.playtest) {
                                if(action==0) work.key(SDL_SCANCODE_S,SDL_KMOD_CTRL,false);
                                if(action==1) work.history(false);
                                if(action==2) work.history(true);
                                if(action==4) { work.mode(0); work.key(SDL_SCANCODE_I,SDL_KMOD_NONE,false); }
                            }
                        } else if(work.view.playtest) {
                            continue;
                        } else if(y>=43 && y<71 && x>=14 && x<534) work.mode(int(x-14)/132);
                        else if(work.view.mode>=2 && x>=1004 && x<1253 && y>=672 && y<694) {
                            work.view.motion=int(x-1004)/83;
                            work.view.time=0;
                            work.view.animated=true;
                        }
                        else if(x>=992 && y>=76 && y<454) {
                            const int row=int(y-76)/18+work.view.listOffset;
                            if(work.view.mode<2 && row<int(work.doc.scene.entities.size()))
                                work.view.entity=work.doc.scene.hierarchy().at(row);
                            if(work.view.mode>=2 && row<int(work.doc.scene.rig.bones.size()))
                                work.view.bone=row;
                        } else if(viewHit(x,y)) {
                            work.viewportClick(x,y,bool(SDL_GetModState()&SDL_KMOD_SHIFT),viewport);
                        }
                    }
                }
                if(e.type==SDL_EVENT_MOUSE_BUTTON_UP && e.button.button==SDL_BUTTON_RIGHT) orbiting=false;
                if(e.type==SDL_EVENT_MOUSE_BUTTON_UP && e.button.button==SDL_BUTTON_LEFT)
                    work.endDrag(true);
                if(e.type==SDL_EVENT_WINDOW_FOCUS_LOST) { orbiting=false; work.endDrag(false); }
                if(e.type==SDL_EVENT_MOUSE_MOTION && work.view.movingAxis>=0) {
                    work.drag(e.motion.x,e.motion.y);
                    continue;
                }
                if(e.type==SDL_EVENT_MOUSE_MOTION && (orbiting || (work.view.playtest && work.view.firstPerson))) {
                    work.view.orbit-=e.motion.xrel*.009f;
                    work.view.lift=std::clamp(work.view.lift+e.motion.yrel*.008f,
                        work.view.firstPerson?-1.32f:.08f,1.40f);
                }
                if(e.type==SDL_EVENT_MOUSE_WHEEL) {
                    if(e.wheel.mouse_x>=992 && e.wheel.mouse_y>=76 && e.wheel.mouse_y<454) {
                        const int count=work.view.mode<2?int(work.doc.scene.entities.size()):
                                                         int(work.doc.scene.rig.bones.size());
                        work.view.listOffset=std::clamp(work.view.listOffset-int(e.wheel.y),
                                                       0,std::max(0,count-21));
                    } else {
                        work.view.distance=std::clamp(work.view.distance*std::pow(.89f,e.wheel.y),2.7f,72.f);
                    }
                }
            } catch(const std::exception& ex) { work.view.status=ex.what(); }
        }
        const bool lockMouse=work.view.playtest && work.view.firstPerson;
        if(lockMouse!=mouseLocked) {
            SDL_SetWindowRelativeMouseMode(window.get(),lockMouse);
            mouseLocked=lockMouse;
        }
        const auto now=Clock::now();
        const float dt=std::min(.05f,std::chrono::duration<float>(now-previous).count());
        if(work.view.playtest) {
            const bool wasMoving=work.view.animated;
            work.walk(SDL_GetKeyboardState(nullptr),dt);
            const bool worldChanged=work.advancePlaytest(dt);
            dirty=dirty || worldChanged || wasMoving!=work.view.animated;
        }
        if(work.view.animated) work.view.time+=dt;
        previous=now;
        if(dirty || work.view.animated) {
            frame(renderer.get(),viewport,work.doc,work.view);
            dirty=false;
        }
        SDL_Delay(work.view.animated?12:16);
    }
}

}
