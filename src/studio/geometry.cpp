#include "studio.hpp"
#include <algorithm>
#include <fstream>
#include <numbers>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace studio {
Rotation euler(Vec deg) {
    constexpr float radians=std::numbers::pi_v<float>/180;
    const auto cx=std::cos(deg.x*radians), sx=std::sin(deg.x*radians);
    const auto cy=std::cos(deg.y*radians), sy=std::sin(deg.y*radians);
    const auto cz=std::cos(deg.z*radians), sz=std::sin(deg.z*radians);
    return Rotation{{cy,0,-sy},{0,1,0},{sy,0,cy}}.then(
        Rotation{{1,0,0},{0,cx,sx},{0,-sx,cx}}).then(
        Rotation{{cz,sz,0},{-sz,cz,0},{0,0,1}});
}

float Terrain::height(float x,float z) const {
    const auto gx=std::clamp((x-origin)/step,0.f,float(n-1));
    const auto gz=std::clamp((z-origin)/step,0.f,float(n-1));
    const int xi=std::min(int(gx),n-2), zi=std::min(int(gz),n-2);
    const float u=gx-xi,v=gz-zi;
    const int i=zi*n+xi;
    const float a=heights[i],b=heights[i+1],c=heights[i+n],d=heights[i+n+1];
    // Interpola na mesma diagonal usada pelos triângulos do terreno.
    return u+v<=1 ? a+(b-a)*u+(c-a)*v : d+(c-d)*(1-u)+(b-d)*(1-v);
}

Mesh Terrain::mesh() const {
    Mesh result;
    for(int z=0;z<n;++z) for(int x=0;x<n;++x)
        result.vertices.push_back({origin+step*x,heights[z*n+x],origin+step*z});
    for(int z=0;z<n-1;++z) for(int x=0;x<n-1;++x) {
        const int a=z*n+x,b=a+1,c=a+n,d=c+1;
        const auto p=result.vertices[a];
        const int noise=((x*17+z*13)%7)-3;
        const bool road=std::abs(p.x+std::sin(p.z*.12f)*3.1f)<2.0f && p.z<13;
        Color shade=road?Color{141+noise,117+noise,87+noise}:
                         Color{80+noise,112+noise,71+noise};
        result.faces.push_back({{a,c,b},shade});
        result.faces.push_back({{b,c,d},shade});
    }
    return result;
}

Skinned skin(const Rig& rig,const std::vector<Vec>& pose) {
    Skinned result;
    std::vector<Rotation> rotation;
    for(std::size_t i=0;i<rig.bones.size();++i) {
        const auto& bone=rig.bones[i];
        const auto local=euler(pose[i]);
        if(bone.parent<0) {
            result.joints.push_back(bone.bind);
            rotation.push_back(local);
        } else {
            const auto parent=static_cast<std::size_t>(bone.parent);
            result.joints.push_back(result.joints[parent]+rotation[parent].apply(
                bone.bind-rig.bones[parent].bind));
            rotation.push_back(rotation[parent].then(local));
        }
    }
    // Cada osso transforma o vértice da pose de repouso para o espaço da pose atual.
    for(std::size_t i=0;i<rig.mesh.vertices.size();++i) {
        Vec deformed{};
        for(auto influence:rig.weights[i]) {
            const auto j=influence.joint;
            deformed=deformed+(result.joints[j]+rotation[j].apply(
                rig.mesh.vertices[i]-rig.bones[j].bind))*influence.weight;
        }
        result.vertices.push_back(deformed);
    }
    return result;
}

std::vector<int> Scene::hierarchy() const {
    std::vector<int> order;
    auto append=[&](const auto& self,int parent)->void {
        for(int i=0;i<int(entities.size());++i) {
            if(entities[i].parent!=parent) continue;
            order.push_back(i);
            self(self,i);
        }
    };
    append(append,-1);
    return order;
}

Vec Scene::worldPoint(int index,Vec local) const {
    const auto& e=entities[index];
    return euler(e.rotation).apply(local*e.scale)+
           Vec{e.position.x,e.position.y+terrain.height(e.position.x,e.position.z),e.position.z};
}

namespace {
Vec localToBox(const Collider& box,Vec p) {
    p=p-box.center;
    return {dot(p,box.axes.x),dot(p,box.axes.y),dot(p,box.axes.z)};
}
Collider alignedBounds(const std::vector<Vec>& points,int entity) {
    constexpr float limit=std::numeric_limits<float>::infinity();
    Vec lo{limit,limit,limit},hi{-limit,-limit,-limit};
    for(const auto p:points) {
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
    }
    return {(lo+hi)*.5f,(hi-lo)*.5f,{},entity};
}

float hitSegment(Vec from,Vec to,const Collider& box,float margin) {
    const auto a=localToBox(box,from);
    const auto d=localToBox(box,to)-a;
    const std::array<float,3> start{a.x,a.y,a.z},delta{d.x,d.y,d.z};
    const std::array<float,3> half{box.half.x+margin,box.half.y+margin,box.half.z+margin};
    float enter=0,exit=1;
    for(int i=0;i<3;++i) {
        if(std::abs(delta[i])<1e-6f) {
            if(std::abs(start[i])>half[i]) return 1;
            continue;
        }
        float near=(-half[i]-start[i])/delta[i],far=(half[i]-start[i])/delta[i];
        if(near>far) std::swap(near,far);
        enter=std::max(enter,near);
        exit=std::min(exit,far);
        if(enter>exit) return 1;
    }
    return enter;
}

float penetration(Vec point,float foot,float height,float radius,const Collider& box) {
    if(foot+.14f>=box.center.y+box.half.y || foot+height<=box.center.y-box.half.y)
        return 0.f;
    const auto p=localToBox(box,point);
    const auto dx=std::abs(p.x)-box.half.x, dz=std::abs(p.z)-box.half.z;
    if(dx<=0 && dz<=0) return radius-std::max(dx,dz);
    return std::max(0.f,radius-std::hypot(std::max(0.f,dx),std::max(0.f,dz)));
}
}

Vec colliderCorner(const Collider& box,int i) {
    return box.center+box.axes.apply({i&1?box.half.x:-box.half.x,
                                     i&2?box.half.y:-box.half.y,
                                     i&4?box.half.z:-box.half.z});
}

std::vector<Collider> buildColliders(const Scene& scene) {
    std::vector<Collider> out;
    for(int i=0;i<int(scene.entities.size());++i) {
        const auto& e=scene.entities[i];
        if(i==scene.actor || !e.solid) continue;
        if(e.boxes.empty()) {
            std::vector<Vec> world;
            for(const auto p:scene.meshes[i].vertices) world.push_back(scene.worldPoint(i,p));
            if(!world.empty()) out.push_back(alignedBounds(world,i));
            continue;
        }
        const auto axes=euler(e.rotation);
        for(const auto& shape:e.boxes) {
            const Collider box{scene.worldPoint(i,(shape.lo+shape.hi)*.5f),
                               (shape.hi-shape.lo)*(.5f*e.scale),axes,i};
            if(std::abs(axes.y.y-1.f)<1e-5f) {
                out.push_back(box);
            } else {
                std::vector<Vec> world;
                for(int corner=0;corner<8;++corner) world.push_back(colliderCorner(box,corner));
                out.push_back(alignedBounds(world,i));
            }
        }
    }
    return out;
}

float cameraClearance(Vec focus,Vec desired,const std::vector<Collider>& colliders,int ignore) {
    float distance=1;
    for(const auto& c:colliders) if(c.entity!=ignore) distance=std::min(distance,hitSegment(focus,desired,c,.12f));
    return distance;
}

Vec moveCharacter(const Terrain& t,const std::vector<Collider>& colliders,
                  Vec local,Vec displacement,float radius,float height) {
    const float maxPoint=t.origin+(t.n-1)*t.step;
    return moveCharacter([&](float x,float z,float margin) -> std::optional<float> {
        if(x<t.origin+margin || x>maxPoint-margin || z<t.origin+margin || z>maxPoint-margin)
            return std::nullopt;
        return t.height(x,z);
    },colliders,local,displacement,radius,height);
}

Vec moveCharacter(const GroundSampler& ground,const std::vector<Collider>& colliders,
                  Vec local,Vec displacement,float radius,float height) {
    const int steps=std::max(1,int(std::ceil(std::hypot(displacement.x,displacement.z)/.10f)));
    displacement=displacement*(1.f/steps);
    auto valid=[&](Vec from,Vec to) {
        const auto destination=ground(to.x,to.z,radius);
        if(!destination) return false;
        const auto source=ground(from.x,from.z,0);
        if(!source) return false;
        const auto y=*destination+to.y;
        const auto previousHeight=*source+from.y;
        if(std::abs(y-*source-from.y)>.04f+std::hypot(to.x-from.x,to.z-from.z)*.85f) return false;
        for(const auto& c:colliders) {
            const auto depth=penetration(to,y,height,radius,c);
            if(depth>0 && depth>=penetration(from,previousHeight,height,radius,c)-.00001f)
                return false;
        }
        return true;
    };
    for(int i=0;i<steps;++i) {
        Vec next=local+Vec{displacement.x,0,0};
        if(displacement.x!=0 && valid(local,next)) local=next;
        next=local+Vec{0,0,displacement.z};
        if(displacement.z!=0 && valid(local,next)) local=next;
    }
    return local;
}

Mesh loadObj(const fs::path& path) {
    std::ifstream file(path);
    if(!file) throw std::runtime_error("cannot open OBJ: "+path.string());
    Mesh mesh;
    Color color{153,160,155};
    std::string line;
    std::unordered_map<std::string,Color> materials;
    auto readMaterials=[&](const std::string& name) {
        const fs::path relative(name);
        if(relative.empty() || relative!=relative.filename())
            throw std::runtime_error("MTL needs a filename relative to the OBJ");
        const auto folder=fs::weakly_canonical(fs::absolute(path).parent_path());
        const auto material=fs::weakly_canonical(folder/relative);
        if(material.parent_path()!=folder) throw std::runtime_error("MTL resolves outside mesh directory");
        std::ifstream mtl(material);
        if(!mtl) throw std::runtime_error("cannot open MTL: "+name);
        std::string row, current;
        while(std::getline(mtl,row)) {
            std::istringstream in(row);
            std::string type;
            in>>type;
            if(type=="newmtl") in>>current;
            if(type=="Kd" && !current.empty()) {
                float a,b,c;
                if(!(in>>a>>b>>c) || !std::isfinite(a+b+c))
                    throw std::runtime_error("invalid diffuse MTL color");
                materials[current]={int(std::clamp(a,0.f,1.f)*255),
                                    int(std::clamp(b,0.f,1.f)*255),
                                    int(std::clamp(c,0.f,1.f)*255)};
            }
        }
    };
    while(std::getline(file,line)) {
        std::istringstream in(line);
        std::string type;
        in>>type;
        if(type=="v") {
            Vec p;
            if(!(in>>p.x>>p.y>>p.z) || !std::isfinite(p.x+p.y+p.z)
                || std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})>10000)
                throw std::runtime_error("invalid OBJ vertex");
            mesh.vertices.push_back(p);
        } else if(type=="mtllib") {
            std::string name;
            while(in>>name && !name.starts_with('#')) readMaterials(name);
        } else if(type=="usemtl") {
            std::string name;
            in>>name;
            color=materials.contains(name)?materials.at(name):Color{153,160,155};
        } else if(type=="f") {
            std::vector<int> face;
            std::string token;
            while(in>>token && !token.starts_with('#')) {
                token=token.substr(0,token.find('/'));
                std::size_t end{};
                const int raw=std::stoi(token,&end);
                const int index=raw<0?int(mesh.vertices.size())+raw:raw-1;
                if(end!=token.size() || raw==0 || index<0 || index>=int(mesh.vertices.size()))
                    throw std::runtime_error("invalid OBJ index");
                face.push_back(index);
                if(face.size()>256) throw std::runtime_error("OBJ polygon too large");
            }
            if(face.size()<3) throw std::runtime_error("OBJ face needs three vertices");
            for(std::size_t i=2;i<face.size();++i)
                mesh.faces.push_back({{face[0],face[i-1],face[i]},color});
        }
        if(mesh.vertices.size()>100000 || mesh.faces.size()>100000)
            throw std::runtime_error("OBJ exceeds studio triangle budget");
    }
    if(mesh.faces.empty()) throw std::runtime_error("OBJ contains no faces");
    return mesh;
}
Json cookMesh(const fs::path& obj, const fs::path& output) {
    const auto mesh=loadObj(obj);
    auto vertices=Json::array(), faces=Json::array();
    for(const auto& p:mesh.vertices) vertices.push_back({p.x,p.y,p.z});
    for(const auto& f:mesh.faces)
        faces.push_back({f.vertices[0],f.vertices[1],f.vertices[2],f.color.r,f.color.g,f.color.b});
    const auto bytes=Json::to_cbor({{"format","reif-mesh"},{"version",1},{"vertices",vertices},{"faces",faces}});
    std::ofstream file(output,std::ios::binary|std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    file.close();
    if(!file) throw std::runtime_error("cannot write cooked mesh");
    return {{"ok",true},{"vertices",mesh.vertices.size()},{"triangles",mesh.faces.size()}};
}

Mesh loadMesh(const fs::path& path) {
    if(path.extension()!=".rmesh") return loadObj(path);
    if(fs::file_size(path)>12*1024*1024) throw std::runtime_error("cooked mesh exceeds size budget");
    std::ifstream file(path,std::ios::binary);
    const auto data=Json::from_cbor(file);
    if(data.at("format")!="reif-mesh" || data.at("version")!=1)
        throw std::runtime_error("unsupported cooked mesh");
    const auto& vertices=data.at("vertices");
    const auto& faces=data.at("faces");
    if(!vertices.is_array() || vertices.empty() || vertices.size()>100000 ||
       !faces.is_array() || faces.empty() || faces.size()>100000)
        throw std::runtime_error("invalid cooked mesh counts");
    Mesh mesh;
    for(const auto& vertex:vertices) {
        const auto values=vertex.get<std::array<float,3>>();
        for(float v:values) if(!std::isfinite(v) || std::abs(v)>10000)
            throw std::runtime_error("invalid cooked vertex");
        mesh.vertices.push_back({values[0],values[1],values[2]});
    }
    for(const auto& face:faces) {
        if(!face.is_array() || face.size()!=6) throw std::runtime_error("invalid cooked face");
        for(const auto& component:face)
            if(!component.is_number_integer()) throw std::runtime_error("invalid cooked face component");
        const auto values=face.get<std::array<std::int64_t,6>>();
        for(int i=0;i<3;++i) if(values[i]<0 || values[i]>=static_cast<std::int64_t>(mesh.vertices.size()) ||
            values[i+3]<0 || values[i+3]>255) throw std::runtime_error("invalid cooked face range");
        mesh.faces.push_back({{int(values[0]),int(values[1]),int(values[2])},
                             {int(values[3]),int(values[4]),int(values[5])}});
    }
    return mesh;
}

}
