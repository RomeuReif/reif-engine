#include "environment.hpp"
#include "world.hpp"

#include <algorithm>
#include <numbers>
#include <stdexcept>

namespace ri {
namespace {
void pine(studio::Mesh& mesh,Vec origin,float height) {
    constexpr studio::Color colors[]{{76,103,71},{58,93,68},{72,118,81}};
    for(int layer=0;layer<3;++layer) {
        const int first=int(mesh.vertices.size());
        const float radius=height*(.23f-layer*.047f);
        const float heightOffset=height*(.23f+layer*.20f);
        for(int i=0;i<7;++i) {
            const float angle=i*2*std::numbers::pi_v<float>/7;
            mesh.vertices.push_back(origin+Vec{radius*std::cos(angle),heightOffset,radius*std::sin(angle)});
        }
        mesh.vertices.push_back(origin+Vec{0,heightOffset+height*.39f,0});
        for(int i=0;i<7;++i) mesh.faces.push_back({{first+i,first+(i+1)%7,first+7},colors[layer]});
    }
}
}

CellCoord CellStream::coordinate(float x,float z) const {
    return {int(std::floor(x/config_.size)),int(std::floor(z/config_.size))};
}

std::vector<CellCoord> CellStream::desired(Vec center) const {
    const auto id=coordinate(center.x,center.z);
    std::vector<CellCoord> wanted;
    for(int z=std::max(config_.min.z,id.z-config_.radius);z<=std::min(config_.max.z,id.z+config_.radius);++z)
        for(int x=std::max(config_.min.x,id.x-config_.radius);x<=std::min(config_.max.x,id.x+config_.radius);++x)
            wanted.push_back({x,z});
    return wanted;
}

bool CellStream::contains(float x,float z) const {
    const auto id=coordinate(x,z);
    return id.x>=config_.min.x && id.x<=config_.max.x && id.z>=config_.min.z && id.z<=config_.max.z;
}

Cell CellStream::load(CellCoord id) const {
    const auto file=config_.folder/(std::to_string(id.x)+"_"+std::to_string(id.z)+".json");
    return parse(id,readJson(file));
}

Cell CellStream::parse(CellCoord id,const Json& data) const {
    const int n=config_.samples;
    const float spacing=config_.size/(n-1);
    Cell cell;
    const auto& heights=data.at("heights");
    if(!heights.is_array() || heights.size()!=std::size_t(n*n)) throw std::runtime_error("invalid cell height count");
    for(int z=0;z<n;++z) for(int x=0;x<n;++x) {
        const float y=heights[n*z+x].get<float>();
        if(!std::isfinite(y) || std::abs(y)>100) throw std::runtime_error("invalid cell height");
        cell.heights.push_back(y);
        cell.ground.vertices.push_back({id.x*config_.size+x*spacing,y,id.z*config_.size+z*spacing});
    }
    for(int z=0;z<n-1;++z) for(int x=0;x<n-1;++x) {
        const int i=z*n+x;
        cell.ground.faces.push_back({{i,i+n,i+1},{94,112,66}});
        cell.ground.faces.push_back({{i+1,i+n,i+n+1},{94,112,66}});
    }
    const auto& props=data.at("pines");
    if(!props.is_array() || props.size()>64) throw std::runtime_error("invalid cell props");
    for(const auto& prop:props) {
        const auto p=readVec(prop,1500);
        if(coordinate(p.x,p.z)!=id) throw std::runtime_error("prop outside cell");
        pine(cell.scenery,p,3.4f+std::sin(p.x*.81f+p.z*.22f)*1.3f);
    }
    return cell;
}

std::optional<float> CellStream::height(float x,float z) const {
    const auto id=coordinate(x,z);
    const auto found=active.find(id);
    if(found==active.end()) return std::nullopt;
    const int n=config_.samples;
    const float spacing=config_.size/(n-1);
    const auto gx=std::clamp((x-id.x*config_.size)/spacing,0.f,float(n-1));
    const auto gz=std::clamp((z-id.z*config_.size)/spacing,0.f,float(n-1));
    const int px=std::min(int(gx),n-2), pz=std::min(int(gz),n-2);
    const float u=gx-px,v=gz-pz;
    const auto& h=found->second.heights;
    const int i=pz*n+px;
    if(u+v<=1) return h[i]+(h[i+1]-h[i])*u+(h[i+n]-h[i])*v;
    return h[i+n+1]+(h[i+n]-h[i+n+1])*(1-u)+(h[i+1]-h[i+n+1])*(1-v);
}

Json CellStream::inspect() const {
    auto cells=Json::array();
    for(const auto& [id,cell]:active) cells.push_back({id.x,id.z});
    return {{"active",cells},{"resident",active.size()},{"peak",peak},{"visited",visited.size()},
            {"unloaded",unloads},{"budget",(config_.radius*2+1)*(config_.radius*2+1)},
            {"catalog",(config_.max.x-config_.min.x+1)*(config_.max.z-config_.min.z+1)}};
}

void Atmosphere::advance(float dt) {
    if(hoursPerSecond==0) return;
    hour=std::fmod(hour+dt*hoursPerSecond,24.f);
    const float angle=(hour-6.f)*std::numbers::pi_v<float>/12.f;
    const float solar=std::sin(angle);
    const float daylight=std::clamp(solar*2.5f+.2f,0.f,1.f);
    const float twilight=std::clamp(1.f-std::abs(solar)*3.3f,0.f,1.f)*.75f;
    light=studio::unit({-std::cos(angle)*.8f,std::max(solar,.1f),.27f});
    color=Vec{3.7f,3.1f,2.6f}*daylight+Vec{1.45f,.47f,.24f}*twilight;
    sky=Vec{.055f,.074f,.14f}*(1-daylight)+Vec{.50f,.66f,.75f}*daylight+
        Vec{.23f,.073f,.019f}*twilight;
    ambient=.19f+.81f*daylight;
}

float Dust::random() {
    seed_=seed_*1664525u+1013904223u;
    return float(seed_>>8)/16777216.f;
}
void Dust::emit(Vec origin,int count) {
    for(int i=0;i<count && particles_.size()<96;++i) {
        const float life=.38f+random()*.92f;
        particles_.push_back({origin+Vec{(random()-.5f)*.20f,.03f,(random()-.5f)*.20f},
            {(random()-.5f)*1.7f,.4f+random(),(random()-.5f)*1.7f},life,life,.07f+random()*.08f});
        ++emitted_;
    }
}
void Dust::tick(float dt) {
    for(auto& particle:particles_) {
        particle.remaining-=dt;
        particle.position=particle.position+particle.velocity*dt;
        particle.velocity.y+=.30f*dt;
        particle.size+=dt*.12f;
    }
    std::erase_if(particles_,[](const Particle& p){return p.remaining<=0;});
}
}
