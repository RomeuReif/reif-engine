#include "world.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace ri {
namespace {
std::string read(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("cannot open " + path.string());
    std::ostringstream data;
    data << stream.rdbuf();
    if (stream.bad()) throw std::runtime_error("cannot read " + path.string());
    return data.str();
}

std::string name(const Json& value) {
    const auto result = value.get<std::string>();
    if (result.empty() || result.size() > 96) throw std::runtime_error("invalid name or ID");
    return result;
}

AuthoredBody readBody(const Json& data) {
    const auto id = name(data.at("id"));
    const auto kind = data.at("motion").get<std::string>();
    if (kind != "dynamic" && kind != "fixed") throw std::runtime_error("motion must be dynamic or fixed");
    const auto half = readVec(data.at("halfExtents"), 8);
    if (std::min({half.x, half.y, half.z}) < .06f) throw std::runtime_error("invalid box size");
    const float mass = kind == "dynamic" ? data.at("mass").get<float>() : 0;
    if (kind == "dynamic" && (!std::isfinite(mass) || mass < .2f || mass > 10000))
        throw std::runtime_error("mass must be in [.2, 10000] kg");
    const auto color = readVec(data.value("color", Json::array({161, 140, 100})), 255);
    if (std::min({color.x, color.y, color.z}) < 0) throw std::runtime_error("negative color channel");
    const auto position = readVec(data.at("position"), 1500);
    const auto rotation = studio::euler(readVec(data.value("rotation", Json::array({0,0,0})),180));
    return {id, name(data.value("label", Json(id))), {position,rotation},
            {kind == "dynamic" ? BodyKind::dynamic : BodyKind::fixed,half,mass},
            {-1,{int(color.x),int(color.y),int(color.z)}}};
}

Project parseProject(const fs::path& path, const Json& data) {
    if (data.at("schemaVersion") != 1) throw std::runtime_error("unsupported world schema");
    const fs::path relative(data.at("scene").get<std::string>());
    if (relative.empty() || relative.is_absolute() || relative.has_root_name())
        throw std::runtime_error("scene needs a relative path");
    Project project{studio::load(path.parent_path()/relative),{}};
    if(data.contains("streaming")) {
        const auto& settings=data.at("streaming");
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
        project.stream=StreamConfig{path.parent_path()/folder,lo,hi,size,radius,samples};
        const auto& origin=project.source.scene.entities[project.source.scene.actor].position;
        if(!CellStream(*project.stream).contains(origin.x,origin.z))
            throw std::runtime_error("character starts outside streamed catalog");
    }
    if(data.contains("clock")) {
        const auto& clock=data.at("clock");
        project.atmosphere.hour=clock.at("hour").get<float>();
        project.atmosphere.hoursPerSecond=clock.at("hoursPerSecond").get<float>();
        if(!std::isfinite(project.atmosphere.hour) || project.atmosphere.hour<0 || project.atmosphere.hour>=24 ||
           !std::isfinite(project.atmosphere.hoursPerSecond) || project.atmosphere.hoursPerSecond<0 ||
           project.atmosphere.hoursPerSecond>24) throw std::runtime_error("invalid world clock");
        project.atmosphere.advance(0);
    }
    if(data.contains("animationGraph")) {
        const auto pathValue=fs::path(data.at("animationGraph").get<std::string>());
        if(pathValue.empty() || pathValue.is_absolute() || pathValue.has_root_name())
            throw std::runtime_error("animation graph path must be relative");
        const auto graph=readJson(path.parent_path()/pathValue);
        if(graph.at("schemaVersion")!=1) throw std::runtime_error("unsupported animation graph schema");
        auto value=[&](const char* key) {
            const auto n=graph.at(key).get<float>();
            if(!std::isfinite(n) || n<=0 || n>12) throw std::runtime_error("invalid animation speed");
            return n;
        };
        auto& motion=project.motion;
        motion.idleThreshold=value("idleThreshold");
        motion.runThreshold=value("runThreshold");
        motion.walkBlendEnd=value("walkBlendEnd");
        motion.runBlendStart=value("runBlendStart");
        motion.runBlendEnd=value("runBlendEnd");
        if(motion.idleThreshold>=motion.walkBlendEnd || motion.walkBlendEnd>motion.runBlendStart ||
           motion.runBlendStart>motion.runThreshold || motion.runThreshold>motion.runBlendEnd ||
           motion.runBlendStart==motion.runBlendEnd)
            throw std::runtime_error("animation speed thresholds are out of order");
        const auto& hands=graph.at("upperBody").at("handTargets");
        motion.handTargets={readVec(hands.at("left"),3),readVec(hands.at("right"),3)};
    }
    const auto& rows = data.at("entities");
    if (!rows.is_array() || rows.size() > 128) throw std::runtime_error("invalid entities array");
    std::unordered_set<std::string> ids{"@terrain"};
    for (const auto& entity: project.source.scene.entities) {
        if(entity.id.starts_with("@cell/") || !ids.insert(entity.id).second)
            throw std::runtime_error("reserved ECS ID in scene: "+entity.id);
    }
    for (const auto& row: rows) {
        auto body = readBody(row);
        if (body.id.starts_with("@cell/") || !ids.insert(body.id).second) throw std::runtime_error("duplicate entity " + body.id);
        const auto& t = project.source.scene.terrain;
        const auto end = t.origin + (t.n-1)*t.step;
        const auto p = body.transform.position;
        if (project.stream ? !CellStream(*project.stream).contains(p.x,p.z) :
            (p.x < t.origin || p.x > end || p.z < t.origin || p.z > end))
            throw std::runtime_error("body outside terrain " + body.id);
        project.additions.push_back(std::move(body));
    }
    return project;
}

class EditLock {
public:
    explicit EditLock(fs::path target):directory_(std::move(target)) {
        directory_ += ".world-lock";
        if (!fs::create_directory(directory_)) throw std::runtime_error("world manifest already has an edit lock");
    }
    ~EditLock() {
        std::error_code cleanup;
        fs::remove(stage(),cleanup);
        fs::remove(directory_,cleanup);
    }
    fs::path stage() const { return directory_/"stage.json"; }
private:
    fs::path directory_;
};
}

Entity Registry::create(std::string id, std::string label) {
    if (lookup_.contains(id)) throw std::runtime_error("duplicate entity " + id);
    const auto entity = next_++;
    lookup_.emplace(id,entity);
    ids_.emplace(entity,std::move(id));
    labels_.emplace(entity,std::move(label));
    order_.push_back(entity);
    return entity;
}

void Registry::remove(Entity e) {
    const auto key = id(e);
    lookup_.erase(key);
    ids_.erase(e);
    labels_.erase(e);
    transforms.erase(e);
    bodies.erase(e);
    renderables.erase(e);
    std::erase(order_,e);
}

Entity Registry::find(const std::string& name) const {
    const auto it = lookup_.find(name);
    if (it == lookup_.end()) throw std::runtime_error("unknown entity " + name);
    return it->second;
}
const std::string& Registry::id(Entity e) const { return ids_.at(e); }
const std::string& Registry::label(Entity e) const { return labels_.at(e); }

AuthoredBody parseBody(const Json& data) { return readBody(data); }
Json readJson(const fs::path& path) { return Json::parse(read(path)); }
Vec readVec(const Json& data, float limit) {
    if (!data.is_array() || data.size() != 3) throw std::runtime_error("expected three vector coordinates");
    Vec out{data[0].get<float>(),data[1].get<float>(),data[2].get<float>()};
    if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z) ||
        std::max({std::abs(out.x),std::abs(out.y),std::abs(out.z)}) > limit)
        throw std::runtime_error("vector outside limits");
    return out;
}
Json vectorJson(Vec vector) { return Json::array({vector.x,vector.y,vector.z}); }
Project parseWorld(const fs::path& path,const Json& data) { return parseProject(path,data); }
Project loadProject(const fs::path& path) { return parseWorld(path,readJson(path)); }

Json editProject(const fs::path& path, const std::string& operation, const std::string& argument) {
    if (fs::is_symlink(path)) throw std::runtime_error("manifest cannot be a symlink");
    const EditLock lock(path);
    const auto original = read(path);
    auto document = Json::parse(original);
    auto& entities = document.at("entities");
    std::string id;
    if (operation == "create") {
        auto body = readJson(argument);
        id = name(body.at("id"));
        entities.push_back(std::move(body));
    } else {
        id = argument;
        const auto it = std::ranges::find_if(entities,[&](const auto& body) { return body.at("id") == id; });
        if (it == entities.end()) throw std::runtime_error("remove can only delete authored world additions");
        entities.erase(it);
    }
    parseProject(path,document);
    std::ofstream stream(lock.stage(),std::ios::binary);
    stream.exceptions(std::ios::failbit|std::ios::badbit);
    stream << document.dump(2) << '\n';
    stream.close();
    if (read(path) != original) throw std::runtime_error("world manifest changed during edit");
#ifdef _WIN32
    if (!MoveFileExW(lock.stage().c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cannot replace world manifest");
#else
    fs::rename(lock.stage(),path);
#endif
    return {{"ok",true},{"operation",operation},{"entity",id}};
}
}
