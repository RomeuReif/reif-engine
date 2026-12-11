#include "environment.hpp"

#include <algorithm>
#include <fstream>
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

StreamConfig parseStreamConfig(const fs::path& base,const Json& settings) {
    const auto folder=fs::path(settings.at("directory").get<std::string>());
    if(folder.empty() || folder.is_absolute() || folder.has_root_name())
        throw std::runtime_error("cell directory must be relative");
    const auto limits=[&](const char* key) {
        const auto& cell=settings.at(key);
        if(!cell.is_array() || cell.size()!=2 || !cell[0].is_number_integer() || !cell[1].is_number_integer())
            throw std::runtime_error("invalid cell bounds");
        const auto x=cell[0].get<double>(),z=cell[1].get<double>();
        if(std::abs(x)>48 || std::abs(z)>48) throw std::runtime_error("cell bounds exceed coordinate budget");
        return CellCoord{int(x),int(z)};
    };
    const auto lo=limits("min"),hi=limits("max");
    const int radius=settings.at("radius").get<int>(),samples=settings.at("samples").get<int>();
    const auto size=settings.at("size").get<float>();
    if(lo.x>hi.x || lo.z>hi.z || radius<1 || radius>2 || samples<3 || samples>33 ||
       !std::isfinite(size) || size<4 || size>64)
        throw std::runtime_error("invalid streaming config");
    return {base/folder,lo,hi,size,radius,samples};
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
    return x>=config_.min.x*config_.size && x<(config_.max.x+1)*config_.size &&
           z>=config_.min.z*config_.size && z<(config_.max.z+1)*config_.size;
}

Json CellStream::read(CellCoord id) const {
    const auto file=config_.folder/(std::to_string(id.x)+"_"+std::to_string(id.z)+".json");
    std::ifstream input(file);
    if(!input) throw std::runtime_error("cannot open "+file.string());
    return Json::parse(input);
}

Cell CellStream::load(CellCoord id) const { return parse(id,read(id)); }

std::vector<float> CellStream::parseHeights(const Json& data) const {
    const auto& heights=data.at("heights");
    const auto n=config_.samples;
    if(!heights.is_array() || heights.size()!=std::size_t(n*n)) throw std::runtime_error("invalid cell height count");
    std::vector<float> result;
    result.reserve(heights.size());
    for(const auto& value:heights) {
        const float y=value.get<float>();
        if(!std::isfinite(y) || std::abs(y)>100) throw std::runtime_error("invalid cell height");
        result.push_back(y);
    }
    return result;
}

Cell CellStream::parse(CellCoord id,const Json& data) const {
    const int n=config_.samples;
    const float spacing=config_.size/(n-1);
    Cell cell;
    cell.heights=parseHeights(data);
    for(int z=0;z<n;++z) for(int x=0;x<n;++x)
        cell.ground.vertices.push_back({id.x*config_.size+x*spacing,cell.heights[n*z+x],id.z*config_.size+z*spacing});
    for(int z=0;z<n-1;++z) for(int x=0;x<n-1;++x) {
        const int i=z*n+x;
        cell.ground.faces.push_back({{i,i+n,i+1},{94,112,66}});
        cell.ground.faces.push_back({{i+1,i+n,i+n+1},{94,112,66}});
    }
    const auto& props=data.at("pines");
    if(!props.is_array() || props.size()>64) throw std::runtime_error("invalid cell props");
    for(const auto& prop:props) {
        if(!prop.is_array() || prop.size()!=3) throw std::runtime_error("expected three vector coordinates");
        const Vec p{prop[0].get<float>(),prop[1].get<float>(),prop[2].get<float>()};
        if(!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) ||
           std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})>1500)
            throw std::runtime_error("vector outside limits");
        if(coordinate(p.x,p.z)!=id) throw std::runtime_error("prop outside cell");
        pine(cell.scenery,p,3.4f+std::sin(p.x*.81f+p.z*.22f)*1.3f);
    }
    return cell;
}

std::optional<float> CellStream::height(float x,float z) const {
    const auto id=coordinate(x,z);
    const auto found=active.find(id);
    if(found==active.end()) return std::nullopt;
    return sample(id,found->second.heights,x,z);
}

float CellStream::sample(CellCoord id,const std::vector<float>& h,float x,float z) const {
    const int n=config_.samples;
    const float spacing=config_.size/(n-1);
    const auto gx=std::clamp((x-id.x*config_.size)/spacing,0.f,float(n-1));
    const auto gz=std::clamp((z-id.z*config_.size)/spacing,0.f,float(n-1));
    const int px=std::min(int(gx),n-2), pz=std::min(int(gz),n-2);
    const float u=gx-px,v=gz-pz;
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

} // namespace ri
