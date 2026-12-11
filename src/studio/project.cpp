#include "studio.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <unordered_map>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace studio {
namespace {
std::string read(const fs::path& path) {
    std::ifstream file(path,std::ios::binary);
    if(!file) throw std::runtime_error("cannot open "+path.string());
    std::ostringstream out;
    out<<file.rdbuf();
    if(file.bad()) throw std::runtime_error("cannot read "+path.string());
    return out.str();
}
std::string fingerprint(const std::string& text) {
    std::uint64_t hash=14695981039346656037ull;
    for(unsigned char c:text) hash=(hash^c)*1099511628211ull;
    std::ostringstream out;
    out<<std::hex<<std::setw(16)<<std::setfill('0')<<hash;
    return out.str();
}
void array(const Json& j,std::size_t min,std::size_t max,const char* name) {
    if(!j.is_array() || j.size()<min || j.size()>max)
        throw std::runtime_error(std::string("invalid array: ")+name);
}
int integer(const Json& j,int min,int max,const char* name) {
    if(!j.is_number_integer() || j<min || j>max)
        throw std::runtime_error(std::string("invalid integer: ")+name);
    return j.get<int>();
}
float number(const Json& j,float min,float max,const char* name) {
    if(!j.is_number()) throw std::runtime_error(std::string("expected number: ")+name);
    const double n=j.get<double>();
    if(!std::isfinite(n) || n<min || n>max)
        throw std::runtime_error(std::string("outside numeric bounds: ")+name);
    return float(n);
}
Vec vector(const Json& j,float min,float max,const char* name) {
    array(j,3,3,name);
    return {number(j[0],min,max,name),number(j[1],min,max,name),number(j[2],min,max,name)};
}
Json serial(Vec v) { return Json::array({v.x,v.y,v.z}); }
std::string label(const Json& j) {
    auto s=j.get<std::string>();
    if(s.empty() || s.size()>96) throw std::runtime_error("invalid identifier or name");
    return s;
}
fs::path assetPath(const fs::path& base,const Json& j) {
    const auto s=label(j);
    const fs::path name(s);
    if(name!=name.filename() || name=="." || name=="..")
        throw std::runtime_error("asset needs a filename next to scene: "+s);
    const auto folder=fs::weakly_canonical(base.empty()?fs::current_path():base);
    const auto path=fs::weakly_canonical(folder/name);
    if(path.parent_path()!=folder) throw std::runtime_error("asset resolves outside scene directory");
    return path;
}
int boneIndex(const Rig& rig,const std::string& name) {
    const auto it=std::ranges::find(rig.bones,name,&Bone::id);
    if(it==rig.bones.end()) throw std::runtime_error("unknown bone: "+name);
    return int(it-rig.bones.begin());
}
std::size_t entityIndex(const Json& objects,const std::string& name) {
    for(std::size_t i=0;i<objects.size();++i) if(objects[i].at("id")==name) return i;
    throw std::runtime_error("unknown entity: "+name);
}
Json prefabRow(Json entity) {
    for(const char* key:{"id","parent","prefab","position"}) entity.erase(key);
    return entity;
}

Vec angles(Rotation rotation) {
    const auto pitch=std::asin(std::clamp(-rotation.z.y,-1.f,1.f));
    constexpr float degrees=57.295779513f;
    if(std::abs(std::cos(pitch))<1e-4f)
        return {pitch*degrees,std::atan2(-rotation.x.z,rotation.x.x)*degrees,0};
    return {pitch*degrees,std::atan2(rotation.z.x,rotation.z.z)*degrees,
            std::atan2(rotation.x.y,rotation.y.y)*degrees};
}

void transformChildren(Json& objects,const Json& old,const Json& revised,const Terrain& terrain) {
    const auto rotationOf=[](const Json& row) {return euler(vector(row.at("rotation"),-180,180,"rotation"));};
    const auto positionOf=[&](const Json& row) {
        auto p=vector(row.at("position"),-1500,1500,"position");
        p.y+=terrain.height(p.x,p.z);
        return p;
    };
    const auto prior=rotationOf(old), next=rotationOf(revised);
    const Rotation inverse{{prior.x.x,prior.y.x,prior.z.x},{prior.x.y,prior.y.y,prior.z.y},
                           {prior.x.z,prior.y.z,prior.z.z}};
    const auto delta=next.then(inverse);
    const auto origin=positionOf(old), target=positionOf(revised);
    const auto scale=number(revised.at("scale"),.1f,12,"scale")/old.at("scale").get<float>();
    std::unordered_set<std::string> descendants{old.at("id").get<std::string>()};
    // Iterate to a fixed point because JSON entity order is independent of parent order.
    bool found=true;
    while(found) {
        found=false;
        for(auto& candidate:objects) {
            const auto id=candidate.at("id").get<std::string>();
            if(descendants.contains(id) || !descendants.contains(candidate.value("parent",std::string{}))) continue;
            descendants.insert(id);
            found=true;
            auto position=target+delta.apply((positionOf(candidate)-origin)*scale);
            position.y-=terrain.height(position.x,position.z);
            candidate["position"]=serial(position);
            candidate["rotation"]=serial(angles(delta.then(rotationOf(candidate))));
            candidate["scale"]=candidate.at("scale").get<float>()*scale;
        }
    }
}

Weights parseWeights(const Json& j,const Rig& rig) {
    array(j,1,4,"weights");
    Weights row;
    float total=0;
    for(const auto& entry:j) {
        const int id=boneIndex(rig,label(entry.at("bone")));
        if(std::ranges::find(row,id,&Influence::joint)!=row.end())
            throw std::runtime_error("duplicate bone influence");
        const auto weight=number(entry.at("weight"),.000001f,1,"weight");
        row.push_back({id,weight});
        total+=weight;
    }
    if(std::abs(total-1.f)>.0001f)
        throw std::runtime_error("vertex influences must sum to 1");
    for(auto& entry:row) entry.weight/=total;
    return row;
}
Rig rigFrom(const Json& j) {
    integer(j.at("schemaVersion"),1,1,"rig schemaVersion");
    Rig rig;
    const auto& bones=j.at("bones");
    array(bones,1,80,"bones");
    std::unordered_set<std::string> ids;
    for(const auto& b:bones) {
        const auto id=label(b.at("id"));
        if(!ids.insert(id).second) throw std::runtime_error("duplicate bone: "+id);
        const int parent=rig.bones.empty()?integer(b.at("parent"),-1,-1,"root parent"):
            integer(b.at("parent"),0,int(rig.bones.size())-1,"bone parent");
        rig.bones.push_back({id,parent,vector(b.at("bind"),-30,30,"bind")});
    }
    const auto& vertices=j.at("vertices");
    array(vertices,3,30000,"vertices");
    for(const auto& v:vertices) {
        rig.mesh.vertices.push_back(vector(v.at("position"),-40,40,"position"));
        rig.weights.push_back(parseWeights(v.at("weights"),rig));
    }
    const auto& triangles=j.at("triangles");
    array(triangles,1,80000,"triangles");
    for(const auto& face:triangles) {
        const auto& i=face.at("indices");
        const auto& c=face.at("color");
        array(i,3,3,"indices");
        array(c,3,3,"color");
        const int max=int(rig.mesh.vertices.size())-1;
        const std::array<int,3> indices{integer(i[0],0,max,"index"),
            integer(i[1],0,max,"index"),integer(i[2],0,max,"index")};
        if(indices[0]==indices[1] || indices[1]==indices[2] || indices[0]==indices[2])
            throw std::runtime_error("degenerate rig triangle");
        rig.mesh.faces.push_back({indices,
            {integer(c[0],0,255,"red"),integer(c[1],0,255,"green"),integer(c[2],0,255,"blue")}});
    }
    return rig;
}
struct Lock {
    fs::path path;
    explicit Lock(const fs::path& scene):path(scene) {
        path+=".studio-lock";
        if(!fs::create_directory(path)) throw std::runtime_error("scene already locked");
    }
    ~Lock() {
        std::error_code ec;
        fs::remove(path/"stage.json",ec);
        fs::remove(path,ec);
    }
    Lock(const Lock&)=delete;
    Lock& operator=(const Lock&)=delete;
};
}

Scene parse(const Json& j,const fs::path& base) {
    integer(j.at("schemaVersion"),1,1,"scene schemaVersion");
    Scene scene;
    scene.id=label(j.at("id"));
    const auto& grid=j.at("terrain");
    auto& terrain=scene.terrain;
    terrain.n=integer(grid.at("size"),2,96,"terrain.size");
    terrain.step=number(grid.at("spacing"),.25f,20,"terrain.spacing");
    terrain.origin=number(grid.at("origin"),-1500,1500,"terrain.origin");
    const auto total=terrain.n*terrain.n;
    const auto& heights=grid.at("heights");
    array(heights,total,total,"terrain.heights");
    for(const auto& h:heights) terrain.heights.push_back(number(h,-20,35,"height"));
    scene.rig=rigFrom(Json::parse(read(assetPath(base,j.at("rig")))));
    scene.pose.resize(scene.rig.bones.size());
    const auto& poses=j.at("pose");
    const auto& overrides=j.at("weightOverrides");
    if(!poses.is_object() || !overrides.is_array()) throw std::runtime_error("invalid pose or overrides");
    for(const auto& [name,angles]:poses.items())
        scene.pose[boneIndex(scene.rig,name)]=vector(angles,-180,180,"pose");
    std::unordered_set<int> edited;
    for(const auto& override:overrides) {
        const int id=integer(override.at("vertex"),0,int(scene.rig.weights.size())-1,"vertex");
        if(!edited.insert(id).second) throw std::runtime_error("duplicate vertex override");
        scene.rig.weights[id]=parseWeights(override.at("weights"),scene.rig);
    }
    std::unordered_set<std::string> ids;
    std::unordered_map<std::string,Mesh> cache;
    const auto& objects=j.at("entities");
    array(objects,1,128,"entities");
    scene.actor=-1;
    for(const auto& row:objects) {
        Entity e{label(row.at("id")),label(row.at("label")),label(row.at("asset")),
                 vector(row.at("position"),-1500,1500,"position"),
                 vector(row.at("rotation"),-180,180,"rotation"),
                 number(row.at("scale"),.1f,12,"scale"),row.value("solid",false)};
        if(row.contains("collisionBoxes")) {
            const auto& boxes=row.at("collisionBoxes");
            array(boxes,1,64,"collisionBoxes");
            for(const auto& box:boxes) {
                const auto lo=vector(box.at("min"),-100,100,"collision.min");
                const auto hi=vector(box.at("max"),-100,100,"collision.max");
                if(lo.x>=hi.x || lo.y>=hi.y || lo.z>=hi.z)
                    throw std::runtime_error("collision box needs positive extents: "+e.id);
                e.boxes.push_back({lo,hi});
            }
        }
        if(row.contains("light")) {
            const auto& light=row.at("light");
            e.lightRadius=number(light.at("radius"),.1f,30.f,"light.radius");
            e.lightPower=number(light.at("power"),0,1,"light.power");
            const auto c=vector(light.at("color"),0,255,"light.color");
            e.lightColor={int(c.x),int(c.y),int(c.z)};
        }
        const auto use=row.value("interaction",std::string{});
        if(use=="door") {
            e.interaction=Interaction::door;
            e.swing=row.contains("swing")?number(row.at("swing"),-120,120,"swing"):90.f;
            if(!e.solid || e.boxes.empty() || std::abs(e.swing)<10)
                throw std::runtime_error("door needs solid boxes and a hinge angle");
        } else if(use=="supply") e.interaction=Interaction::supply;
        else if(use=="radio") e.interaction=Interaction::radio;
        else if(use=="item") e.interaction=Interaction::item;
        else if(use=="container") e.interaction=Interaction::container;
        else if(use=="hazard") e.interaction=Interaction::hazard;
        else if(use=="npc") e.interaction=Interaction::npc;
        else if(!use.empty()) throw std::runtime_error("invalid interaction: "+use);
        if(row.contains("rules")) {
            const auto& rules=row.at("rules");
            if(!rules.is_object()) throw std::runtime_error("rules must be an object");
            for(const auto& [key,value]:rules.items()) {
                if(key=="requiresItem") e.rules.requiresItem=label(value);
                else if(key=="grantsItem") e.rules.grantsItem=label(value);
                else if(key=="requiresEntity") e.rules.requiresEntity=label(value);
                else if(key=="consumeRequiredItem") e.rules.consumeRequiredItem=value.get<bool>();
                else throw std::runtime_error("unknown interaction rule: "+key);
            }
        }
        const auto kind=e.interaction;
        if((kind==Interaction::item || kind==Interaction::container) && e.rules.grantsItem.empty())
            throw std::runtime_error("item or container requires grantsItem: "+e.id);
        if(kind!=Interaction::item && kind!=Interaction::container && !e.rules.grantsItem.empty())
            throw std::runtime_error("grantsItem requires an item or container: "+e.id);
        if(kind==Interaction::hazard && (!e.solid || e.rules.requiresItem.empty() || !e.rules.consumeRequiredItem))
            throw std::runtime_error("hazard requires collision and a consumable: "+e.id);
        if(e.rules.consumeRequiredItem && (e.rules.requiresItem.empty() || (kind==Interaction::door || kind==Interaction::npc)))
            throw std::runtime_error("consumption requires a required item and a single-use interaction: "+e.id);
        if((kind==Interaction::none || kind==Interaction::supply) && row.contains("rules"))
            throw std::runtime_error("rules require a supported gameplay interaction: "+e.id);
        if(row.contains("npc")) {
            const auto& npc=row.at("npc");
            if(kind!=Interaction::npc || !npc.is_object() || e.solid)
                throw std::runtime_error("npc settings require a non-solid NPC: "+e.id);
            NpcRules config;
            config.hitPoints=integer(npc.value("hitPoints",Json(1)),1,16,"npc.hitPoints");
            config.speed=number(npc.value("speed",Json(1.5f)),.1f,5,"npc.speed");
            const auto patrol=npc.value("patrol",Json::array());
            if(!patrol.is_array() || patrol.size()>24 || patrol.size()==1)
                throw std::runtime_error("NPC patrol needs zero or 2 to 24 waypoints: "+e.id);
            const auto upper=terrain.origin+(terrain.n-1)*terrain.step;
            for(const auto& waypoint:patrol) {
                array(waypoint,2,2,"NPC waypoint [x,z]");
                config.patrol.push_back({number(waypoint[0],terrain.origin+.26f,upper-.26f,"waypoint.x"),
                                         e.position.y,number(waypoint[1],terrain.origin+.26f,upper-.26f,"waypoint.z")});
            }
            e.npc=std::move(config);
        } else if(kind==Interaction::npc) throw std::runtime_error("NPC requires npc settings: "+e.id);
        if(row.contains("spawn")) {
            const auto& spawn=row.at("spawn");
            if(kind!=Interaction::item || !spawn.is_object() || e.lightRadius>0)
                throw std::runtime_error("spawn rules require an unlit item: "+e.id);
            const auto afterDeath=label(spawn.at("afterDeath"));
            const auto delay=integer(spawn.value("delayTicks",Json(0)),0,3600,"spawn.delayTicks");
            const auto offset=vector(spawn.value("offset",Json::array({0,0,0})),-32,32,"spawn.offset");
            e.drop=DropRule{afterDeath,delay,offset};
        }
        if(e.interaction!=Interaction::none && e.asset=="@character")
            throw std::runtime_error("character cannot have an object interaction");
        if((e.interaction==Interaction::supply || e.interaction==Interaction::item) && e.solid)
            throw std::runtime_error("supplies must be non-solid");
        if(!ids.insert(e.id).second) throw std::runtime_error("duplicate entity "+e.id);
        const auto upper=terrain.origin+(terrain.n-1)*terrain.step;
        if(e.position.x<terrain.origin || e.position.x>upper ||
           e.position.z<terrain.origin || e.position.z>upper)
            throw std::runtime_error("entity outside terrain: "+e.id);
        if(e.asset=="@character") {
            if(scene.actor>=0) throw std::runtime_error("expected one character");
            scene.actor=int(scene.entities.size());
            scene.meshes.emplace_back();
        } else {
            if(!cache.contains(e.asset)) cache.emplace(e.asset,loadMesh(assetPath(base,e.asset)));
            scene.meshes.push_back(cache.at(e.asset));
        }
        scene.entities.push_back(std::move(e));
    }
    if(scene.actor<0) throw std::runtime_error("scene has no character");
    const auto prefabs=j.value("prefabs",Json::object());
    if(!prefabs.is_object() || prefabs.size()>128) throw std::runtime_error("invalid prefab library");
    for(const auto& [name,prefab]:prefabs.items()) {
        label(name);
        if(!prefab.is_object() || label(prefab.at("asset"))=="@character")
            throw std::runtime_error("prefab needs a mesh");
    }
    for(std::size_t i=0;i<objects.size();++i) {
        const auto& row=objects[i];
        if(row.contains("prefab") && !prefabs.contains(label(row.at("prefab"))))
            throw std::runtime_error("unknown prefab instance");
        if(!row.contains("parent")) continue;
        const int parent=int(entityIndex(objects,label(row.at("parent"))));
        if(int(i)==scene.actor || parent==scene.actor)
            throw std::runtime_error("character cannot participate in the object hierarchy");
        scene.entities[i].parent=parent;
    }
    std::unordered_set<std::string> itemSources;
    for(const auto& e:scene.entities)
        if(!e.rules.grantsItem.empty()) itemSources.insert(e.rules.grantsItem);
    for(auto& e:scene.entities) {
        if(e.drop) {
            auto& drop=*e.drop;
            drop.source=int(entityIndex(objects,drop.afterDeath));
            const auto& source=scene.entities[drop.source];
            if(!source.npc) throw std::runtime_error("spawn source must be an NPC: "+drop.afterDeath);
            const auto check=[&](Vec position) {
                const auto p=position+drop.offset;
                const auto hi=terrain.origin+(terrain.n-1)*terrain.step;
                if(p.x<terrain.origin || p.x>hi || p.z<terrain.origin || p.z>hi)
                    throw std::runtime_error("drop position outside terrain: "+e.id);
            };
            check(source.position);
            for(const auto point:source.npc->patrol) check(point);
        }
        if(!e.rules.requiresItem.empty() && !itemSources.contains(e.rules.requiresItem))
            throw std::runtime_error("required item has no source: "+e.rules.requiresItem);
        if(e.rules.requiresEntity.empty()) continue;
        const auto& target=scene.entities[entityIndex(objects,e.rules.requiresEntity)];
        if(target.id==e.id || (target.interaction!=Interaction::door && target.interaction!=Interaction::container &&
           target.interaction!=Interaction::hazard && target.interaction!=Interaction::radio &&
           target.interaction!=Interaction::npc))
            throw std::runtime_error("invalid required entity: "+e.rules.requiresEntity);
    }
    // Check reachability of the authored rule graph independently of level geometry.
    std::unordered_set<std::string> unlocked, granted;
    bool progress;
    do {
        progress=false;
        for(const auto& e:scene.entities) {
            if(e.interaction==Interaction::none || unlocked.contains(e.id)) continue;
            const auto& rule=e.rules;
            if((!rule.requiresItem.empty() && !granted.contains(rule.requiresItem)) ||
               (!rule.requiresEntity.empty() && !unlocked.contains(rule.requiresEntity)) ||
               (e.drop && !unlocked.contains(e.drop->afterDeath))) continue;
            unlocked.insert(e.id);
            if(!rule.grantsItem.empty()) granted.insert(rule.grantsItem);
            progress=true;
        }
    } while(progress);
    for(const auto& e:scene.entities)
        if(e.interaction!=Interaction::none && !unlocked.contains(e.id))
            throw std::runtime_error("interaction dependency has no reachable source: "+e.id);
    if(scene.hierarchy().size()!=scene.entities.size()) throw std::runtime_error("hierarchy cycle");
    return scene;
}

Document load(const fs::path& path) {
    return load(path,read(path));
}

Document load(const fs::path& path,const std::string& source) {
    auto data=Json::parse(source);
    auto scene=parse(data,path.parent_path());
    return {path,std::move(data),std::move(scene),fingerprint(source)};
}

Json describeRig(const Scene& s) {
    auto bones=Json::array();
    for(const auto& b:s.rig.bones) bones.push_back({{"id",b.id},{"parent",b.parent},{"bind",serial(b.bind)}});
    return {{"joints",bones},{"vertices",s.rig.mesh.vertices.size()},
            {"triangles",s.rig.mesh.faces.size()},{"maxInfluences",4}};
}
Json inspect(const Document& d) {
    return {{"ok",true},{"revision",d.revision},{"scene",d.scene.id},
            {"entities",d.data.at("entities")},{"prefabs",d.data.value("prefabs",Json::object())},{"terrain",{{"size",d.scene.terrain.n},
            {"spacing",d.scene.terrain.step},{"triangles",2*(d.scene.terrain.n-1)*(d.scene.terrain.n-1)}}},
            {"colliderCount",buildColliders(d.scene).size()},
            {"rig",describeRig(d.scene)},{"weightOverrides",d.data.at("weightOverrides").size()}};
}
Json inspectPose(const Scene& s) {
    const auto result=skin(s.rig,s.pose);
    Json joints=Json::object();
    for(std::size_t i=0;i<result.joints.size();++i)
        joints[s.rig.bones[i].id]=serial(result.joints[i]);
    float maxShift=0,sumError=0;
    for(std::size_t i=0;i<s.rig.weights.size();++i) {
        float total=0;
        for(const auto& w:s.rig.weights[i]) total+=w.weight;
        sumError=std::max(sumError,std::abs(1.f-total));
        const auto v=result.vertices[i]-s.rig.mesh.vertices[i];
        maxShift=std::max(maxShift,std::sqrt(dot(v,v)));
    }
    return {{"ok",true},{"jointPositions",joints},{"largestVertexDisplacement",maxShift},
            {"maxWeightSumError",sumError}};
}
void mutate(Json& data,const Scene& before,const Json& op) {
    const auto type=label(op.at("op"));
    if(type=="add") {
        const auto asset=label(op.at("asset"));
        if(asset=="@character") throw std::runtime_error("add expects an OBJ asset");
        data.at("entities").push_back({{"id",label(op.at("id"))},{"label",label(op.at("label"))},
             {"asset",asset},{"position",op.at("position")},{"rotation",op.value("rotation",serial({}))},
             {"scale",op.value("scale",1.f)},{"solid",op.value("solid",false)}});
    } else if(type=="prefab-save" || type=="prefab-instance") {
        auto& objects=data.at("entities");
        const auto prefab=label(op.at("prefab"));
        if(!data.contains("prefabs")) data["prefabs"]=Json::object();
        auto& library=data.at("prefabs");
        if(type=="prefab-save") {
            if(library.contains(prefab)) throw std::runtime_error("prefab already exists");
            library[prefab]=prefabRow(objects.at(entityIndex(objects,label(op.at("entity")))));
        } else {
            auto entity=library.at(prefab);
            entity["id"]=label(op.at("id"));
            entity["label"]=op.value("label",entity.at("label"));
            entity["position"]=op.at("position");
            entity["prefab"]=prefab;
            objects.push_back(std::move(entity));
        }
    } else if(type=="mesh") {
        auto& objects=data.at("entities");
        auto& entity=objects.at(entityIndex(objects,label(op.at("entity"))));
        const auto asset=label(op.at("asset"));
        if(entity.at("asset")=="@character" || asset=="@character")
            throw std::runtime_error("mesh requires a scenery entity and a mesh");
        entity["asset"]=asset;
    } else if(type=="reparent") {
        auto& objects=data.at("entities");
        auto& entity=objects.at(entityIndex(objects,label(op.at("entity"))));
        const auto& parent=op.at("parent");
        if(parent.is_null()) entity.erase("parent");
        else entity["parent"]=label(parent);
    } else if(type=="transform" || type=="duplicate" || type=="remove") {
        auto& objects=data.at("entities");
        const auto index=entityIndex(objects,label(op.at("entity")));
        auto& entity=objects.at(index);
        if(type!="transform" && entity.at("asset")=="@character")
            throw std::runtime_error("the scene needs its character");
        if(type=="remove") {
            const auto id=entity.at("id");
            for(auto& child:objects) if(child.value("parent",Json())==id) child.erase("parent");
            objects.erase(index);
            return;
        }
        if(type=="duplicate") {
            auto copy=entity;
            copy["id"]=label(op.at("id"));
            copy["label"]=label(op.at("label"));
            if(op.contains("position")) copy["position"]=op.at("position");
            objects.push_back(std::move(copy));
            return;
        }
        const auto original=entity;
        bool changed=false;
        for(const char* key:{"position","rotation","scale","solid","collisionBoxes","interaction","swing","light","rules","npc","spawn"}) {
            if(op.contains(key)) { entity[key]=op.at(key); changed=true; }
        }
        if(!changed) throw std::runtime_error("transform needs at least one supported property");
        if(entity.at("rotation")!=original.at("rotation") || entity.at("position")!=original.at("position")
            || entity.at("scale")!=original.at("scale"))
            transformChildren(objects,original,entity,before.terrain);
    } else if(type=="pose") {
        const auto id=label(op.at("bone"));
        boneIndex(before.rig,id);
        data.at("pose")[id]=op.at("rotation");
    } else if(type=="weight") {
        const int id=integer(op.at("vertex"),0,int(before.rig.weights.size())-1,"vertex");
        parseWeights(op.at("weights"),before.rig);
        auto& list=data.at("weightOverrides");
        for(auto& entry:list) if(entry.at("vertex")==id) {
            entry["weights"]=op.at("weights");
            return;
        }
        list.push_back({{"vertex",id},{"weights",op.at("weights")}});
    } else if(type=="sculpt") {
        const int n=before.terrain.n;
        const int x=integer(op.at("x"),0,n-1,"x"),z=integer(op.at("z"),0,n-1,"z");
        const int radius=integer(op.at("radius"),0,12,"radius");
        const auto delta=number(op.at("delta"),-4,4,"delta");
        auto& heights=data.at("terrain").at("heights");
        for(int iz=std::max(0,z-radius);iz<=std::min(n-1,z+radius);++iz)
            for(int ix=std::max(0,x-radius);ix<=std::min(n-1,x+radius);++ix) {
                auto& cell=heights[iz*n+ix];
                const auto falloff=std::max(0.f,1.f-std::hypot(float(ix-x),float(iz-z))/(radius+1));
                cell=std::clamp(cell.get<float>()+delta*falloff,-20.f,35.f);
            }
    } else {
        throw std::runtime_error("unknown operation: "+type);
    }
}

std::string save(const fs::path& path,const Json& data,const std::string& revision) {
    if(fs::is_symlink(path)) throw std::runtime_error("scene path is symbolic link");
    const Lock lock(path);
    if(fingerprint(read(path))!=revision) throw std::runtime_error("REVISION_CONFLICT");
    parse(data,path.parent_path());
    const auto result=data.dump(2)+"\n";
    const auto stage=lock.path/"stage.json";
    std::ofstream stream(stage,std::ios::binary);
    stream.exceptions(std::ios::badbit|std::ios::failbit);
    stream<<result;
    stream.close();
    if(fingerprint(read(path))!=revision) throw std::runtime_error("REVISION_CONFLICT");
#ifdef _WIN32
    if(!MoveFileExW(stage.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cannot replace scene");
#else
    fs::rename(stage,path);
#endif
    return fingerprint(result);
}
Json patch(const fs::path& path,const fs::path& request,bool apply) {
    const auto original=load(path);
    const auto p=Json::parse(read(request));
    integer(p.at("schemaVersion"),1,1,"patch schemaVersion");
    if(p.at("baseRevision")!=original.revision) throw std::runtime_error("REVISION_CONFLICT");
    const auto& operations=p.at("operations");
    array(operations,1,128,"operations");
    auto data=original.data;
    for(const auto& op:operations) mutate(data,original.scene,op);
    const auto next=parse(data,path.parent_path());
    const auto revision=apply?save(path,data,original.revision):fingerprint(data.dump(2)+"\n");
    return {{"ok",true},{"applied",apply},{"operations",operations},{"diff",Json::diff(original.data,data)},
            {"revisionBefore",original.revision},{"revisionAfter",revision},
            {"weightOverrides",data.at("weightOverrides").size()},
            {"largestVertexDisplacement",inspectPose(next).at("largestVertexDisplacement")}};
}
}
