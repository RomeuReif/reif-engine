#include "render.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace studio {
namespace {
constexpr float near=0.16f;
const Vec sunlight=unit({-.62f,.65f,.43f});
const Vec sunRight=unit(cross({0,1,0},sunlight));
const Vec sunUp=cross(sunlight,sunRight);
constexpr Color fogTint{164,183,183};
constexpr float shadowDensity=512.f/48.f;
float smooth(float value,float lo,float hi) {
    const float t=std::clamp((value-lo)/(hi-lo),0.f,1.f);
    return t*t*(3-2*t);
}
float noiseAt(int x,int y) {
    auto v=std::uint32_t(x)*0x8da6b343u ^ std::uint32_t(y)*0xd8163841u;
    v^=v>>13;
    v*=0x85ebca6bu;
    return float((v^(v>>16))&65535u)/65535.f;
}
float noise(float x,float y) {
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    const auto u=smooth(x-ix,0,1),v=smooth(y-iy,0,1);
    return std::lerp(std::lerp(noiseAt(ix,iy),noiseAt(ix+1,iy),u),
                     std::lerp(noiseAt(ix,iy+1),noiseAt(ix+1,iy+1),u),v);
}
float edge(Vec u,Vec v,float x,float y) {
    return (x-u.x)*(v.y-u.y)-(y-u.y)*(v.x-u.x);
}
constexpr Color ink{221,229,229}, muted{142,168,169}, mint{111,223,196},
    dark{13,24,30}, panel{20,34,40}, border{40,65,69}, gold{245,192,103};
void color(SDL_Renderer* r,Color c) { SDL_SetRenderDrawColor(r,Uint8(c.r),Uint8(c.g),Uint8(c.b),255); }
void box(SDL_Renderer* r,float x,float y,float w,float h,Color c) {
    color(r,c);
    const SDL_FRect f{x,y,w,h}; SDL_RenderFillRect(r,&f);
}
void line(SDL_Renderer* r,float x,float y,float a,float b,Color c) {
    color(r,c); SDL_RenderLine(r,x,y,a,b);
}
void text(SDL_Renderer* r,float x,float y,std::string_view value,Color c=ink,int size=1) {
    color(r,c);
    const std::string copy(value);
    if(size!=1) SDL_SetRenderScale(r,float(size),float(size));
    SDL_RenderDebugText(r,x/size,y/size,copy.c_str());
    if(size!=1) SDL_SetRenderScale(r,1,1);
}
std::uint32_t pack(Color c) { return 0xff000000u|(c.r<<16)|(c.g<<8)|c.b; }
Color mix(Color a,Color b,float w) {
    return {int(a.r+(b.r-a.r)*w),int(a.g+(b.g-a.g)*w),int(a.b+(b.b-a.b)*w)};
}
Color heatmap(float w) {
    if(w<.5f) return mix({35,89,179},{80,231,184},w*2);
    return mix({80,231,184},{255,87,67},(w-.5f)*2);
}
std::string number(float n) {
    std::ostringstream out; out<<std::fixed<<std::setprecision(2)<<n; return out.str();
}
Color groundColor(Vec p,float distance) {
    const auto cover=noise(p.x*.83f,p.z*.83f);
    const auto grain=std::lerp(noise(p.x*9.f,p.z*9.f),.5f,smooth(distance,12,32));
    const auto meadow=mix({72,98,62},{109,124,77},cover);
    const float roadX=std::abs(p.x+std::sin(p.z*.115f)*2.65f);
    const float edge=1-smooth(roadX+(cover-.5f)*.71f,1.34f,2.12f);
    const float lane=1-smooth(std::abs(roadX-.63f),.09f,.36f);
    const auto dirt=mix({139,121,91},{162,139,105},std::clamp(cover*.62f+lane*.3f,0.f,1.f));
    const auto ground=mix(meadow,dirt,edge*(1-smooth(p.z,15.f,24.f)));
    return mix(ground,grain>.5f?Color{194,185,144}:Color{40,53,42},std::abs(grain-.5f)*.23f);
}
Color lightColor(Color c,float light) { return {int(c.r*light),int(c.g*light),int(c.b*light)}; }
}
Camera::Camera(const Scene& scene,const ViewState& view) {
    const auto& actor=scene.entities[scene.actor];
    const bool rig=view.mode>=2;
    const float focusX=rig?actor.position.x:view.focusX;
    const float focusZ=rig?actor.position.z:view.focusZ;
    const float lift=rig?std::min(view.lift,.50f):view.lift;
    const Vec focus{focusX,scene.terrain.height(focusX,focusZ)+(rig?actor.position.y+actor.scale*.95f:1.03f),focusZ};
    const float d=view.distance*(rig?.52f:1.f);
    position=focus+Vec{std::sin(view.orbit)*std::cos(lift),
                       std::sin(lift),std::cos(view.orbit)*std::cos(lift)}*d;
    forward=unit(focus-position);
    if(view.playtest && view.session) {
        const float clear=cameraClearance(focus,position,view.session->colliders());
        insideView=view.firstPerson || clear*d<.80f;
        if(insideView) {
            position=scene.worldPoint(scene.actor,{0,view.motion==2?1.03f:1.56f,0});
            const float look=view.firstPerson?view.lift:.04f;
            forward=unit({-std::sin(view.orbit)*std::cos(look),-std::sin(look),
                           -std::cos(view.orbit)*std::cos(look)});
        } else {
            position=focus+(position-focus)*std::max(.12f,clear-(clear<.999f?.055f:0.f));
        }
    }
    right=unit(cross(Vec{0,1,0},forward))*-1;
    up=unit(cross(right,forward));
    focal=insideView?495:525;
}
Vec Camera::relative(Vec p) const {
    const auto a=p-position;
    return {dot(a,right),dot(a,up),dot(a,forward)};
}
Vec Camera::project(Vec p) const {
    const auto q=relative(p);
    return {viewWidth*.5f+q.x*focal/q.z,viewHeight*.5f-q.y*focal/q.z,q.z};
}
Vec Camera::ray(float x,float y) const {
    return forward+right*((x-viewWidth*.5f)/focal)+up*((viewHeight*.5f-y)/focal);
}
Gizmo projectGizmo(const Camera& camera,Vec origin) {
    const auto start=camera.project(origin);
    const float size=std::max(.28f,start.z*.19f);
    return {start,{camera.project(origin+axes[0]*size),camera.project(origin+axes[1]*size),
                   camera.project(origin+axes[2]*size)},size};
}
std::vector<Vec> previewPose(const Scene& scene,const ViewState& view) {
    auto pose=scene.pose;
    if(!view.animated && !(view.playtest && view.motion==2)) return pose;
    const bool fast=view.motion==1;
    const bool crouch=view.motion==2;
    const float phase=view.animated?view.time*(fast?9.4f:crouch?4.f:5.8f):0.f;
    for(std::size_t i=0;i<pose.size();++i) {
        const auto& name=scene.rig.bones[i].id;
        const float sign=name.ends_with(".R")?-1.f:1.f;
        const float swing=std::sin(phase)*sign;
        const float planted=std::max(0.f,-swing);
        if(name.starts_with("thigh.")) pose[i].x+=(crouch?-37.f:0) + swing*(fast?43.f:crouch?13.f:27.f);
        if(name.starts_with("shin.")) pose[i].x+=(crouch?57.f:6.f)+planted*(fast?62.f:34.f);
        if(name.starts_with("foot.")) pose[i].x+=(crouch?-24.f:0)-planted*(fast?26.f:16.f);
        if(name.starts_with("toe.")) pose[i].x+=planted*18;
        if(name.starts_with("upper_arm.")) pose[i].x-=swing*(fast?33.f:crouch?10.f:18.f);
        if(name.starts_with("forearm.")) pose[i].x+=(fast?-70.f:crouch?-45.f:-17.f)-swing*10;
        if(name.starts_with("fingers.")) pose[i].x+=(fast?-24.f:-11.f);
        if(name=="hips") pose[i].y+=std::sin(phase)*(fast?7.f:4.f);
        if(name=="spine") pose[i].x+=fast?14.f:crouch?25.f:2.f;
        if(name=="chest") pose[i].y-=std::sin(phase)*(fast?17.f:11.f);
        if(name=="head") pose[i].x-=fast?11.f:crouch?19.f:2.f;
    }
    return pose;
}
Viewport::Viewport(SDL_Renderer* r) : pixels_(viewWidth*viewHeight),depth_(viewWidth*viewHeight),
    shadowDepth_(shadowSize*shadowSize),owners_(viewWidth*viewHeight),
    renderer_(r),texture_(SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,
                              SDL_TEXTUREACCESS_STREAMING,viewWidth,viewHeight)) {
    if(!texture_) throw std::runtime_error(SDL_GetError());
}
Viewport::~Viewport() { SDL_DestroyTexture(texture_); }

Vec Viewport::lightPoint(Vec world) const {
    const auto local=world-shadowCenter_;
    return {shadowSize*.5f+dot(local,sunRight)*shadowDensity,
            shadowSize*.5f+dot(local,sunUp)*shadowDensity,dot(local,sunlight)};
}

void Viewport::castShadow(Vec a,Vec b,Vec c) {
    a=lightPoint(a); b=lightPoint(b); c=lightPoint(c);
    const float area=edge(a,b,c.x,c.y);
    if(std::abs(area)<1e-4f) return;
    const int x0=int(std::clamp(std::floor(std::min({a.x,b.x,c.x})),0.f,float(shadowSize)));
    const int x1=int(std::clamp(std::ceil(std::max({a.x,b.x,c.x})),0.f,float(shadowSize)));
    const int y0=int(std::clamp(std::floor(std::min({a.y,b.y,c.y})),0.f,float(shadowSize)));
    const int y1=int(std::clamp(std::ceil(std::max({a.y,b.y,c.y})),0.f,float(shadowSize)));
    for(int y=y0;y<y1;++y) for(int x=x0;x<x1;++x) {
        const float u=edge(b,c,x+.5f,y+.5f)/area;
        const float v=edge(c,a,x+.5f,y+.5f)/area;
        const float w=1-u-v;
        if(u<0 || v<0 || w<0) continue;
        auto& depth=shadowDepth_[y*shadowSize+x];
        depth=std::max(depth,u*a.z+v*b.z+w*c.z);
    }
}

void Viewport::raster(const Point& a,const Point& b,const Point& c,Color colorValue,bool heat,int owner) {
    const auto area=edge(a.p,b.p,c.p.x,c.p.y);
    if(std::abs(area)<1e-4f) return;
    const int x0=int(std::clamp(std::floor(std::min({a.p.x,b.p.x,c.p.x})),0.f,float(viewWidth)));
    const int x1=int(std::clamp(std::ceil(std::max({a.p.x,b.p.x,c.p.x})),0.f,float(viewWidth)));
    const int y0=int(std::clamp(std::floor(std::min({a.p.y,b.p.y,c.p.y})),0.f,float(viewHeight)));
    const int y1=int(std::clamp(std::ceil(std::max({a.p.y,b.p.y,c.p.y})),0.f,float(viewHeight)));
    const auto plane=cross(b.light-a.light,c.light-a.light);
    const float dzdx=std::abs(plane.z)>1e-5f?std::clamp(-plane.x/plane.z,-.75f,.75f):0.f;
    const float dzdy=std::abs(plane.z)>1e-5f?std::clamp(-plane.y/plane.z,-.75f,.75f):0.f;
    for(int y=y0;y<y1;++y) for(int x=x0;x<x1;++x) {
        const float u=edge(b.p,c.p,x+.5f,y+.5f)/area;
        const float v=edge(c.p,a.p,x+.5f,y+.5f)/area;
        const float w=1-u-v;
        if(u<0 || v<0 || w<0) continue;
        const auto i=y*viewWidth+x;
        const float ap=u*a.p.z,bp=v*b.p.z,cp=w*c.p.z;
        const float iz=ap+bp+cp;
        if(iz<=depth_[i]) continue;
        depth_[i]=iz;
        owners_[i]=owner;
        if(heat) {
            const float influence=(ap*a.weight+bp*b.weight+cp*c.weight)/iz;
            pixels_[i]=pack(heatmap(std::clamp(influence,0.f,1.f)));
            continue;
        }
        const float distance=1/iz;
        const auto l=(a.light*ap+b.light*bp+c.light*cp)*distance;
        const int sx=int(std::floor(l.x-.5f)), sy=int(std::floor(l.y-.5f));
        const float fx=l.x-(sx+.5f),fy=l.y-(sy+.5f);
        float shaded=0;
        if(sx>0 && sy>0 && sx<shadowSize-1 && sy<shadowSize-1) {
            for(int dy:{0,1}) for(int dx:{0,1}) {
                const float sample=l.z+dzdx*(dx-fx)+dzdy*(dy-fy)+.072f;
                const float tap=(dx?fx:1-fx)*(dy?fy:1-fy);
                if(shadowDepth_[(sy+dy)*shadowSize+sx+dx]>sample) shaded+=tap*.37f;
            }
        }
        const auto haze=std::clamp((distance-12.f)*.013f,0.f,.82f);
        const auto world=shadowCenter_+sunRight*((l.x-shadowSize*.5f)/shadowDensity)+
                         sunUp*((l.y-shadowSize*.5f)/shadowDensity)+sunlight*l.z;
        auto tint=colorValue;
        if(owner<0) {
            const float groundLight=.85f+float(colorValue.g)/560.f;
            tint=lightColor(groundColor(world,distance),groundLight);
        }
        tint=lightColor(tint,1-shaded);
        for(const auto& lamp:lights_) {
            const auto ray=world-lamp.position;
            const float att=std::clamp(1-dot(ray,ray)/(lamp.radius*lamp.radius),0.f,1.f);
            tint=mix(tint,lamp.color,att*att*lamp.power*.49f);
        }
        pixels_[i]=pack(mix(tint,fogTint,haze));
    }
}

void Viewport::triangle(const Camera& camera,Vec a,Vec b,Vec c,Color source,
                       const std::array<float,3>& weights,bool heat,int owner) {
    const auto normal=unit(cross(b-a,c-a));
    const float light=.68f+.32f*std::abs(dot(normal,sunlight));
    const auto base=lightColor(source,light);
    std::array<Point,3> input{{{camera.relative(a),lightPoint(a),weights[0]},
        {camera.relative(b),lightPoint(b),weights[1]},{camera.relative(c),lightPoint(c),weights[2]}}};
    std::array<Point,4> clipped{};
    int count=0;
    for(int i=0;i<3;++i) {
        const auto p=input[i],q=input[(i+1)%3];
        const bool inside=p.p.z>=near, ends=q.p.z>=near;
        if(inside) clipped[count++]=p;
        if(inside!=ends) {
            const float t=(near-p.p.z)/(q.p.z-p.p.z);
            clipped[count++]={p.p+(q.p-p.p)*t,p.light+(q.light-p.light)*t,
                              p.weight+(q.weight-p.weight)*t};
        }
    }
    for(int i=0;i<count;++i) {
        auto& p=clipped[i].p;
        const float iz=1/p.z;
        p={viewWidth*.5f+p.x*camera.focal*iz,viewHeight*.5f-p.y*camera.focal*iz,iz};
    }
    for(int i=2;i<count;++i) raster(clipped[0],clipped[i-1],clipped[i],base,heat,owner);
}

int Viewport::entityAt(float x,float y) const {
    if(x<0 || x>=viewWidth || y<0 || y>=viewHeight) return -1;
    return owners_[int(y)*viewWidth+int(x)];
}

bool Viewport::visible(Vec p) const {
    if(p.z<near || p.x<1 || p.x>=viewWidth-1 || p.y<1 || p.y>=viewHeight-1) return false;
    for(int y=int(p.y)-1;y<=int(p.y)+1;++y)
        for(int x=int(p.x)-1;x<=int(p.x)+1;++x) {
            const auto inverse=depth_[y*viewWidth+x];
            if(inverse>0 && p.z<=1/inverse+.065f) return true;
        }
    return false;
}

void Viewport::draw(const Document& doc,const ViewState& view) {
    const auto& scene=doc.scene;
    const Camera camera(scene,view);
    auto skinned=skin(scene.rig,previewPose(scene,view));
    if(view.playtest) {
        // Apoia o ponto mais baixo do modelo no terreno durante a prévia.
        const auto sole=std::ranges::min_element(skinned.vertices,{},&Vec::y)->y;
        for(auto& vertex:skinned.vertices) vertex.y-=sole;
    }
    std::fill(depth_.begin(),depth_.end(),0);
    std::fill(owners_.begin(),owners_.end(),-1);
    std::fill(shadowDepth_.begin(),shadowDepth_.end(),-1e6f);
    const auto& actorEntity=scene.entities[scene.actor];
    shadowCenter_={view.mode>=2?actorEntity.position.x:view.focusX,0,
                   view.mode>=2?actorEntity.position.z:view.focusZ};

    lights_.clear();
    for(int i=0;i<int(scene.entities.size());++i) {
        const auto& e=scene.entities[i];
        if(e.lightPower>0)
            lights_.push_back({scene.worldPoint(i,{}),e.lightRadius,e.lightPower,e.lightColor});
    }
    const auto surface=scene.terrain.mesh();
    const auto skyTop=Color{87,132,147};
    for(int y=0;y<viewHeight;++y) {
        const float altitude=camera.ray(viewWidth*.5f,float(y)).y;
        const auto tint=mix(fogTint,skyTop,std::clamp(altitude*2.2f+.13f,0.f,1.f));
        std::fill_n(pixels_.begin()+y*viewWidth,viewWidth,pack(tint));
    }

    std::vector<std::vector<Vec>> transformed;
    for(int i=0;i<int(scene.entities.size());++i) {
        auto& world=transformed.emplace_back();
        if(view.session && view.session->collected()[i]) continue;
        const auto& model=i==scene.actor?skinned.vertices:scene.meshes[i].vertices;
        const auto& entity=scene.entities[i];
        const auto orient=euler(entity.rotation);
        const auto origin=scene.worldPoint(i,{});
        world.reserve(model.size());
        for(const auto p:model) world.push_back(origin+orient.apply(p*entity.scale));
    }

    for(const auto& f:surface.faces) {
        const auto i=f.vertices;
        castShadow(surface.vertices[i[0]],surface.vertices[i[1]],surface.vertices[i[2]]);
    }
    for(int i=0;i<int(scene.entities.size());++i) {
        const auto& mesh=i==scene.actor?scene.rig.mesh:scene.meshes[i];
        const auto& world=transformed[i];
        if(world.empty()) continue;
        for(const auto& face:mesh.faces) {
            const auto ids=face.vertices;
            castShadow(world[ids[0]],world[ids[1]],world[ids[2]]);
        }
    }
    for(const auto& f:surface.faces) {
        const auto i=f.vertices;
        triangle(camera,surface.vertices[i[0]],surface.vertices[i[1]],surface.vertices[i[2]],f.color);
    }
    for(int i=0;i<int(scene.entities.size());++i) {
        const bool actor=i==scene.actor;
        const auto& mesh=actor?scene.rig.mesh:scene.meshes[i];
        const auto& world=transformed[i];
        if(world.empty() || (actor && camera.insideView)) continue;
        const bool heat=actor && view.mode==3;
        for(const auto& face:mesh.faces) {
            const auto ids=face.vertices;
            std::array<float,3> weights{};
            if(heat) for(int j=0;j<3;++j) for(const auto& entry:scene.rig.weights[ids[j]])
                if(entry.joint==view.bone) weights[j]=entry.weight;
            triangle(camera,world[ids[0]],world[ids[1]],world[ids[2]],face.color,weights,heat,i);
        }
    }
    if(view.mode==0 && !view.playtest) {
        for(int y=1;y<viewHeight-1;++y) for(int x=1;x<viewWidth-1;++x) {
            const auto i=y*viewWidth+x;
            if(owners_[i]==view.entity && (owners_[i-1]!=view.entity || owners_[i+1]!=view.entity ||
               owners_[i-viewWidth]!=view.entity || owners_[i+viewWidth]!=view.entity))
                pixels_[i]=pack(gold);
        }
    }

    if(!SDL_UpdateTexture(texture_,nullptr,pixels_.data(),viewWidth*4))
        throw std::runtime_error(SDL_GetError());
    box(renderer_,0,0,windowWidth,windowHeight,dark);
    box(renderer_,14,75,970,6,border);
    const SDL_FRect target{viewX,viewY,viewWidth,viewHeight};
    SDL_RenderTexture(renderer_,texture_,nullptr,&target);
    const SDL_Rect clip{viewX,viewY,viewWidth,viewHeight};
    SDL_SetRenderClipRect(renderer_,&clip);
    if(view.mode==0 && !view.playtest) {
        const auto marker=projectGizmo(camera,scene.worldPoint(view.entity,{0,.22f,0}));
        if(marker.start.z>near) {
            const std::array<Color,3> colors{{{235,111,102},{126,225,150},{106,171,246}}};
            for(int i:{2,0,1}) {
                const auto p=marker.tips[i];
                if(p.z<=near) continue;
                const auto c=view.movingAxis==i?gold:colors[i];
                line(renderer_,viewX+marker.start.x,viewY+marker.start.y,viewX+p.x,viewY+p.y,c);
                box(renderer_,viewX+p.x-3,viewY+p.y-3,7,7,c);
                text(renderer_,viewX+p.x+5,viewY+p.y-3,std::string(1,"XYZ"[i]),c);
            }
        }
    }
    if(view.showColliders && !view.playtest) {
        for(const auto& collider:buildColliders(scene)) {
            const auto tint=collider.entity==view.entity?gold:mint;
            for(int corner=0;corner<8;++corner) for(int bit:{1,2,4}) if(!(corner&bit)) {
                const auto a=camera.project(colliderCorner(collider,corner));
                const auto b=camera.project(colliderCorner(collider,corner|bit));
                if(a.z>near && b.z>near) line(renderer_,viewX+a.x,viewY+a.y,viewX+b.x,viewY+b.y,tint);
            }
        }
    }
    if(view.skeleton && view.mode>=2) {
        for(int i=0;i<int(scene.rig.bones.size());++i) {
            const auto p=camera.project(scene.worldPoint(scene.actor,skinned.joints[i]));
            if(p.z<near) continue;
            const int parent=scene.rig.bones[i].parent;
            if(parent>=0) {
                const auto q=camera.project(scene.worldPoint(scene.actor,skinned.joints[parent]));
                if(q.z>=near) line(renderer_,p.x+viewX,p.y+viewY,q.x+viewX,q.y+viewY,
                                 i==view.bone || parent==view.bone?gold:mint);
            }
            box(renderer_,p.x+viewX-2,p.y+viewY-2,5,5,i==view.bone?gold:mint);
        }
    }
    if(view.mode==3 && view.vertex>=0) {
        const auto p=camera.project(scene.worldPoint(scene.actor,skinned.vertices[view.vertex]));
        if(p.z>=near) box(renderer_,p.x+viewX-3,p.y+viewY-3,7,7,gold);
    }
    SDL_SetRenderClipRect(renderer_,nullptr);
    box(renderer_,26,93,239,26,{19,37,39});
    text(renderer_,36,102,view.playtest?(camera.insideView?"PLAYTEST / 1A PESSOA":"PLAYTEST / 3A PESSOA"):view.mode>=2?"PERSPECTIVE / BODY RIG":"PERSPECTIVE / VALLEY",mint);
    text(renderer_,15,13,"LINHA DO VALE",ink,2);
    text(renderer_,258,18,"ENGINE STUDIO  /  0.5",mint);
    text(renderer_,1001,19,"SCENE WORKSPACE",muted);
    const std::array<const char*,4> tab{"1  CENA","2  TERRENO","3  RIG","4  PESOS"};
    for(int i=0;i<4;++i) {
        const float x=14+i*132.f;
        box(renderer_,x,43,124,28,i==view.mode?Color{42,76,73}:panel);
        text(renderer_,x+10,53,tab[i],i==view.mode?mint:ink);
    }
    const std::array<const char*,5> toolbar{"SALVAR","DESFAZER","REFAZER",
                                          view.playtest?"PARAR":"JOGAR","IMPORTAR"};
    for(int i=0;i<5;++i) {
        const float x=548+i*87.f;
        box(renderer_,x,43,83,28,i==3?Color{42,76,73}:panel);
        text(renderer_,x+7,53,toolbar[i],i==3?mint:ink);
    }
    box(renderer_,992,43,273,659,panel);
    if(view.playtest && view.session) {
        const auto& session=*view.session;
        const bool mission=std::ranges::any_of(scene.entities,[](const Entity& e) {
            return e.interaction==Interaction::radio;
        });
        text(renderer_,1005,57,mission?"OPERACAO / POSTO FLORESTAL":"PLAYTEST / VISUALIZACAO",mint);
        text(renderer_,1005,87,mission?"OBJETIVO":"EXPLORACAO",ink);
        if(mission) {
            text(renderer_,1005,108,session.supplies()?"[X] Recolher suprimentos":"[ ] Recolher suprimentos",muted);
            text(renderer_,1005,128,session.finished()?"[X] Acionar radio":"[ ] Acionar radio",muted);
        }
        constexpr int mapX=1008,mapY=169,mapSize=240;
        box(renderer_,mapX,mapY,mapSize,mapSize,{26,43,44});
        const auto actor=scene.entities[scene.actor].position;
        const auto map=[&](Vec point) {
            return Vec{mapX+mapSize*.5f+point.x*9.f-actor.x*9.f,
                       mapY+mapSize*.5f+point.z*9.f-actor.z*9.f,0};
        };
        const SDL_Rect mapClip{mapX,mapY,mapSize,mapSize};
        SDL_SetRenderClipRect(renderer_,&mapClip);
        for(const auto& wall:session.colliders()) for(int mask:{0,1,4,5}) {
            const auto a=map(colliderCorner(wall,mask));
            if(!(mask&1)) {
                const auto b=map(colliderCorner(wall,mask|1));
                line(renderer_,a.x,a.y,b.x,b.y,{97,128,121});
            }
            if(!(mask&4)) {
                const auto b=map(colliderCorner(wall,mask|4));
                line(renderer_,a.x,a.y,b.x,b.y,{97,128,121});
            }
        }
        for(int i=0;i<int(scene.entities.size());++i) {
            const auto& e=scene.entities[i];
            if(e.interaction==Interaction::none || session.collected()[i]) continue;
            const auto p=map(e.position);
            box(renderer_,p.x-2,p.y-2,5,5,e.interaction==Interaction::door?muted:gold);
        }
        const auto center=map(actor);
        box(renderer_,center.x-3,center.y-3,7,7,mint);
        line(renderer_,center.x,center.y,center.x-16*std::sin(view.orbit),
             center.y-16*std::cos(view.orbit),mint);
        SDL_SetRenderClipRect(renderer_,nullptr);
        text(renderer_,1005,435,"WASD  MOVER",muted);
        text(renderer_,1005,457,"SHIFT  CORRER  | CTRL  AGACHAR",muted);
        text(renderer_,1005,479,"C  CAMERA  | E  INTERAGIR",muted);
        text(renderer_,1005,501,"ESC  VOLTAR AO EDITOR",muted);
        const int nearby=session.nearby(scene);
        if(nearby>=0) {
            const auto& e=scene.entities[nearby];
            box(renderer_,338,viewY+viewHeight-51,330,31,{17,39,40});
            text(renderer_,353,viewY+viewHeight-40,"E   "+e.label.substr(0,34),mint);
        }
        if(session.finished()) {
            box(renderer_,1003,545,250,33,{42,76,73});
            text(renderer_,1015,557,"RESGATE CONFIRMADO",mint);
        }
        if(camera.insideView) {
            box(renderer_,viewX+viewWidth*.5f-2,viewY+viewHeight*.5f-2,4,4,ink);
        }
    } else {
    text(renderer_,1005,56,view.mode<2 ? "HIERARQUIA" : "ESQUELETO / "+std::to_string(scene.rig.bones.size())+" JUNTAS",mint);
    const auto hierarchy=scene.hierarchy();
    const int count=view.mode<2?int(hierarchy.size()):int(scene.rig.bones.size());
    for(int i=view.listOffset;i<std::min(count,view.listOffset+21);++i) {
        const float y=77+(i-view.listOffset)*18.f;
        const int index=view.mode<2?hierarchy[i]:i;
        const bool selected=index==(view.mode<2?view.entity:view.bone);
        if(selected) box(renderer_,1000,y-1,253,16,{42,76,73});
        const auto& name=view.mode<2?scene.entities[index].label:scene.rig.bones[i].id;
        int depth=0;
        if(view.mode<2) for(int parent=scene.entities[index].parent;parent>=0;parent=scene.entities[parent].parent)
            depth=std::min(8,depth+1);
        text(renderer_,1009+depth*10,y+3,name.substr(0,28-depth),selected?mint:ink);
    }
    const float info=469;
    line(renderer_,1002,info,1255,info,border);
    if(view.mode==0) {
        const auto& e=scene.entities[view.entity];
        text(renderer_,1005,info+14,"INSPECTOR",mint);
        text(renderer_,1005,info+33,e.id,gold);
        text(renderer_,1005,info+53,"X "+number(e.position.x)+"   Z "+number(e.position.z));
        text(renderer_,1005,info+70,"Y "+number(e.position.y)+"   escala "+number(e.scale));
        text(renderer_,1005,info+87,"Giro Y "+number(e.rotation.y));
        constexpr std::array modes{"MOVER","GIRAR","ESCALA"};
        text(renderer_,1005,info+106,std::string(modes[view.gizmoMode])+(view.snap?" | SNAP ON":" | SNAP OFF"),mint);
        text(renderer_,1005,info+124,"G/R/T  gizmo | N  snap",muted);
        text(renderer_,1005,info+142,"Shift+H / H  pai | J  soltar",muted);
        text(renderer_,1005,info+158,"Ctrl+Shift+P / Ctrl+P  prefab",muted);
        text(renderer_,1005,info+174,"Ctrl+D  copiar | Del  excluir",muted);
        text(renderer_,1005,info+192,view.showColliders?"V  ocultar colisores":"V  mostrar colisores",muted);
    } else if(view.mode==1) {
        text(renderer_,1005,info+14,"FERRAMENTA DE TERRENO",mint);
        text(renderer_,1005,info+37,std::to_string(scene.terrain.n)+" x "+
             std::to_string(scene.terrain.n)+" amostras");
        text(renderer_,1005,info+56,number(scene.terrain.step)+" m por amostra");
        text(renderer_,1005,info+84,"Clique  subir",muted);
        text(renderer_,1005,info+103,"Shift + clique  baixar",muted);
        text(renderer_,1005,info+122,"Raio: "+number(scene.terrain.step*2)+" m",muted);
    } else {
        const auto& b=scene.rig.bones[view.bone];
        text(renderer_,1005,info+14,view.mode==2?"POSE LOCAL":"PESO DO OSSO ATIVO",mint);
        text(renderer_,1005,info+33,b.id,gold);
        if(view.mode==2) {
            const auto& a=scene.pose[view.bone];
            text(renderer_,1005,info+55,"RX "+number(a.x)+" RZ "+number(a.z));
            text(renderer_,1005,info+76,"RY "+number(a.y));
            text(renderer_,1005,info+102,"Setas  rotacao X/Z",muted);
            text(renderer_,1005,info+121,"Q/E  rotacao Y | R  zerar",muted);
        } else {
            for(int i=0;i<23;++i) box(renderer_,1005+i*10.f,info+54,10,10,heatmap(i/22.f));
            text(renderer_,1005,info+70,"0.0                       1.0",muted);
            text(renderer_,1005,info+91,view.vertex<0?"Clique em um vertice visivel":
                 "Vertice "+std::to_string(view.vertex),gold);
            int row=0;
            if(view.vertex>=0) for(const auto& w:scene.rig.weights[view.vertex])
                text(renderer_,1005,info+111+16*row++,scene.rig.bones[w.joint].id+"  "+number(w.weight));
            text(renderer_,1005,info+181,"-/=  transfere peso",muted);
        }
    }
    }
    if(view.mode>=2 && !view.playtest) {
        const std::array<const char*,3> motions{"ANDAR","CORRER","AGACHAR"};
        for(int i=0;i<3;++i) {
            const float x=1004+i*83.f;
            box(renderer_,x,672,78,22,i==view.motion && view.animated?Color{42,76,73}:border);
            text(renderer_,x+7,679,motions[i],i==view.motion && view.animated?mint:ink);
        }
    }
    if(view.assetPicker) {
        box(renderer_,302,216,389,245,border);
        box(renderer_,305,219,383,239,dark);
        text(renderer_,323,235,"INSERIR MALHA",mint,2);
        text(renderer_,324,265,"Arquivos OBJ na pasta da cena",muted);
        const int start=std::max(0,view.assetSelection-6);
        for (int i=start;i<std::min(start+7,int(view.assets.size()));++i) {
            const float row=284+(i-start)*18.f;
            if(i==view.assetSelection) box(renderer_,322,row-2,347,17,panel);
            text(renderer_,328,row,view.assets[i].substr(0,42),i==view.assetSelection?mint:ink);
        }
        if(view.assets.empty()) text(renderer_,328,284,"Nenhuma malha OBJ encontrada",gold);
        text(renderer_,324,430,"SETAS  NAVEGAR   ENTER  INSERIR   ESC  SAIR",muted);
    }
    box(renderer_,14,712,1251,33,panel);
    text(renderer_,26,725,"DIREITO+ARRASTAR  ORBITAR   RODA  ZOOM   F5  JOGAR   ESPACO  ANIMAR   CTRL+S  SALVAR   CTRL+Z/Y  HISTORICO",muted);
    if(!view.status.empty()) text(renderer_,912,725,view.status.substr(0,40),mint);
}
}
