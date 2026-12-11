#include "survival/survival.hpp"
#ifdef ENGINE_WITH_STUDIO
#include "world/world.hpp"
#ifdef ENGINE_WITH_VIDEO
#include "world/graphics.hpp"
#endif
#endif

#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <set>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace {
using survival::Json;
namespace fs = std::filesystem;

std::string read(const fs::path& path) {
    if (!fs::is_regular_file(path) || fs::file_size(path) > 4 * 1024 * 1024) {
        throw std::runtime_error("expected a regular file up to 4 MiB");
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(input), {}};
}

void write(const fs::path& path, const std::string& bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    output.close();
    if (!output) throw std::runtime_error("cannot write " + path.string());
}

class SceneLock {
public:
    explicit SceneLock(const fs::path& scene,const std::string& suffix=".edit-lock") : directory_(scene) {
        directory_ += suffix;
        if (!fs::create_directory(directory_)) throw std::runtime_error("scene is locked");
    }

    ~SceneLock() {
        std::error_code error;
        fs::remove_all(directory_, error);
    }

    SceneLock(const SceneLock&) = delete;
    SceneLock& operator=(const SceneLock&) = delete;

    void publish(const fs::path& scene, const std::string& bytes) const {
        const auto staged = directory_ / "stage.json";
        write(staged, bytes);
#ifdef _WIN32
        if (!MoveFileExW(staged.c_str(), scene.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("could not replace scene");
#else
        fs::rename(staged, scene);
#endif
    }

private:
    fs::path directory_;
};

Json description(std::string name, std::string summary, Json properties, Json required) {
    return {{"name", name}, {"description", summary},
            {"inputSchema", {{"type", "object"}, {"properties", properties}, {"required", required},
                             {"additionalProperties", false}}}};
}

Json tools() {
    const Json file = {{"type", "string"}, {"minLength", 1}};
    const Json integer = {{"type", "integer"}};
    const Json empty = Json::object();
    const Json none = Json::array();
    const Json run = {{"scene", file}, {"replay", file}};
    const Json both = {"scene", "replay"};
    auto result=Json::array({
        description("read_scene", "Read a survival scene", {{"scene", file}}, {"scene"}),
        description("edit_entity", "Preview an exit cost or entity rectangle edit",
            {{"scene", file}, {"entity", file}, {"field", {{"enum", {"extractionCost", "x", "y", "width", "height"}}}},
             {"value", integer}}, {"scene", "entity", "field", "value"}),
        description("preview_diff", "Stage guarded RFC 6902 test and replace operations",
            {{"scene", file}, {"diff", {{"type", "array"}, {"minItems", 1}}}}, {"scene", "diff"}),
        description("apply_diff", "Commit a preview after checking the scene against the saved revision",
            {{"transaction", file}}, {"transaction"}),
        description("revert", "Restore the exact backup while the applied revision still matches",
            {{"transaction", file}}, {"transaction"}),
        description("execute_replay", "Execute the replay and its assertions", run, both),
        description("capture_screen", "Capture the final replay frame as BMP", run, both),
        description("read_state", "Read the last replay state", empty, none),
        description("list_logs", "List recent MCP calls and replay events", empty, none),
        description("validate_report", "Validate an applied change and record replay, tests, capture and final state",
            {{"transaction", file}, {"replay", file}}, {"transaction", "replay"})
    });
#ifdef ENGINE_WITH_STUDIO
    const Json operations={{"type","array"},{"minItems",1},{"maxItems",128}};
    const Json coord={{"type","array"},{"items",integer},{"minItems",2},{"maxItems",2}};
    result.push_back(description("studio_inspect","Inspect a Studio scene, collider count, rig and pose",
                                 {{"scene",file}},{"scene"}));
    result.push_back(description("studio_preview","Stage Studio operations: add, mesh, transform, sculpt, pose, weight, prefab-save, prefab-instance, reparent",
                                 {{"scene",file},{"operations",operations}},{"scene","operations"}));
    result.push_back(description("streaming_preview","Stage a streaming radius, interior height sample or cell pines",
        {{"world",file},{"radius",integer},{"cell",coord},{"samples",operations},{"pines",{{"type","array"}}}},{"world"}));
    result.push_back(description("studio_capture","Capture the Studio scene, colliders, rig, weights or terrain",
        {{"scene",file},{"mode",{{"enum",{"scene","colliders","rig","weights","terrain"}}}}},{"scene","mode"}));
    result.push_back(description("studio_diagnose","Explain access and gameplay requirements at the starting pose",
        {{"scene",file},{"target",file}},{"scene","target"}));
    result.push_back(description("studio_play","Replay Studio gameplay and optionally save a report for an applied transaction",
        {{"scene",file},{"replay",file},{"transaction",file},
         {"capture",{{"enum",{"first","third","none"}}}}},{"scene","replay"}));
    const Json replayCase={{"type","object"},{"properties",{{"replay",file},
        {"capture",{{"enum",{"first","third","none"}}}}}},{"required",{"replay"}},{"additionalProperties",false}};
    result.push_back(description("studio_verify","Verify a pending Studio patch against multiple independent replays before apply",
        {{"transaction",file},{"cases",{{"type","array"},{"minItems",1},{"maxItems",8},{"items",replayCase}}}},
        {"transaction","cases"}));
    result.push_back(description("studio_validate","Run a 3D world replay, optional capture and transaction verification",
        {{"world",file},{"replay",file},{"transaction",file},{"backend",{{"enum",{"cpu","gpu","auto","none"}}}}},{"world","replay"}));
#endif
    result.push_back(description("survival_validate_save","Validate the multiplayer survival loop and compare persisted snapshots",
        {{"save",file},{"before",file},{"player",file},{"observer",file}},{"save","player","observer"}));
    result.push_back(description("quest_validate_save","Inspect quest progression, inventory, optional respawn evidence and restart equivalence",
        {{"save",file},{"before",file},{"player",file},{"expectedLife",{{"type","integer"},{"minimum",2}}},
         {"expectedState",{{"enum",{"not_started","in_progress","ready","completed"}}}}},
        {"save","player"}));
    result.push_back(description("studio_validate_save","Check persisted Studio multiplayer state by JSON Pointer, with optional restart comparison",
        {{"save",file},{"before",file},{"checks",{{"type","array"},{"minItems",1},{"maxItems",32}}}},{"save","checks"}));
    return result;
}

class Service {
public:
    explicit Service(fs::path root) : root_(fs::canonical(root)) {
        if (!fs::is_directory(root_)) throw std::runtime_error("workspace must be a directory");
    }

    void log(Json entry) {
        if (logs_.size() >= 64) logs_.erase(logs_.begin());
        logs_.push_back(std::move(entry));
    }

    Json call(const std::string& name, const Json& args) {
        if (name == "list_logs") return logs_;
        if (name == "read_state") return state_;
        if (name == "read_scene") return Json::parse(read(scenePath(args)));
        if (name == "edit_entity") return edit(args);
        if (name == "preview_diff") {
            const auto path = scenePath(args);
            return preview(path, read(path), args.at("diff"));
        }
        if (name == "apply_diff" || name == "revert") return change(args, name == "revert");
        if (name == "execute_replay" || name == "capture_screen") {
            const auto path = scenePath(args);
            return replay(read(path), resolve(args.at("replay").get<std::string>()), name == "capture_screen");
        }
        if (name == "validate_report") return report(args);
        if (name == "survival_validate_save") return validateSurvival(args);
        if (name == "quest_validate_save") return validateQuest(args);
        if (name == "studio_validate_save") return validateStudioSave(args);
#ifdef ENGINE_WITH_STUDIO
        if (name == "studio_inspect") {
            const auto doc=studio::load(scenePath(args));
            return {{"scene",studio::inspect(doc)},{"pose",studio::inspectPose(doc.scene)}};
        }
        if (name == "studio_preview") return studioPreview(args);
        if (name == "streaming_preview") return streamingPreview(args);
        if (name == "studio_validate") return studioValidate(args);
        if (name == "studio_diagnose") {
            auto doc=studio::load(scenePath(args));
            return studio::PlaySession(doc.scene).explain(doc.scene,args.at("target").get<std::string>());
        }
        if (name == "studio_play") return studioPlay(args);
        if (name == "studio_verify") return studioVerify(args);
        if (name == "studio_capture") {
#ifdef ENGINE_WITH_VIDEO
            const auto doc=studio::load(scenePath(args));
            const auto output=resolve(fs::path(".reif-mcp/artifacts")/(newId()+".bmp"));
            fs::create_directories(output.parent_path());
            studio::capture(doc,output,args.at("mode").get<std::string>());
            return {{"status","saved"},{"file",output.lexically_relative(root_).generic_string()}};
#else
            return {{"status","unavailable"}};
#endif
        }
#endif
        throw std::runtime_error("unknown tool: " + name);
    }

private:
    fs::path resolve(const fs::path& relative) const {
        if (relative.empty() || relative.is_absolute() || relative.has_root_name())
            throw std::runtime_error("expected workspace-relative path");
        const auto path = fs::weakly_canonical(root_ / relative);
        const auto local = path.lexically_relative(root_);
        if (local.empty() || local == "." || *local.begin() == "..")
            throw std::runtime_error("path outside workspace");
        return path;
    }

    fs::path scenePath(const Json& args) const {
        const auto path = resolve(args.at("scene").get<std::string>());
        if (path.extension() != ".json") throw std::runtime_error("expected scene JSON");
        return path;
    }

    static survival::Scenario scenario(const Json& data) {
        return survival::parseScenario(data, engine::parseScene(data));
    }

    std::string newId() {
        return std::to_string(std::chrono::system_clock::now().time_since_epoch().count())
            + "-" + std::to_string(++serial_);
    }

    fs::path transactionDirectory(const std::string& id) const {
        if (id.empty() || id.size() > 64 || id.find_first_not_of("0123456789-") != std::string::npos)
            throw std::runtime_error("invalid transaction ID");
        return resolve(fs::path(".reif-mcp/transactions") / id);
    }

    Json edit(const Json& args) {
        const auto path = scenePath(args);
        const auto before = read(path);
        const auto data = Json::parse(before);
        const auto& entities = data.at("entities");
        const auto id = args.at("entity").get<std::string>();
        const auto field = args.at("field").get<std::string>();
        for (std::size_t index = 0; index < entities.size(); ++index) {
            const auto& entity = entities[index];
            if (entity.at("id") != id) continue;
            std::string pointer;
            if (field == "extractionCost" && entity.at("role") == "exit")
                pointer = "/survival/rules/extractionCost";
            else if (field == "x" || field == "y" || field == "width" || field == "height")
                pointer = "/entities/" + std::to_string(index) + "/" + field;
            else throw std::runtime_error("field cannot be edited for this entity");
            return preview(path, before, Json::array({
                {{"op", "test"}, {"path", pointer}, {"value", data.at(Json::json_pointer(pointer))}},
                {{"op", "replace"}, {"path", pointer}, {"value", args.at("value")}}
            }));
        }
        throw std::runtime_error("entity not found");
    }

    Json preview(const fs::path& path, const std::string& before, const Json& diff) {
        if (!diff.is_array() || diff.empty() || diff.size() > 128)
            throw std::runtime_error("diff must contain 1 to 128 operations");
        for (const auto& op : diff) {
            if (op.at("op") != "test" && op.at("op") != "replace")
                throw std::runtime_error("only test and replace are supported");
        }
        const auto original = Json::parse(before);
        scenario(original);
        const auto revised = original.patch(diff);
        scenario(revised);
        if (revised == original) throw std::runtime_error("diff has no effect");
        return stage(path,before,revised,diff,"survival");
    }

    Json stage(const fs::path& path,const std::string& before,const Json& revised,
               const Json& diff,const std::string& kind,Json extra=Json::object()) {
        const auto id = newId();
        const auto directory = transactionDirectory(id);
        fs::create_directories(directory.parent_path());
        if (!fs::create_directory(directory)) throw std::runtime_error("transaction already exists");
        write(directory / "backup.json", before);
        write(directory / "staged.json", revised.dump(2) + "\n");
        Json record = {{"transaction", id}, {"scene", path.lexically_relative(root_).generic_string()},
                       {"diff", diff},{"kind",kind}};
        record.update(extra);
        write(directory / "record.json", record.dump(2) + "\n");
        return record;
    }

    Json change(const Json& args, bool revert) {
        const auto id = args.at("transaction").get<std::string>();
        const auto directory = transactionDirectory(id);
        const auto record = Json::parse(read(directory / "record.json"));
        const auto path = scenePath(record);
        const auto kind=record.value("kind",std::string("survival"));
        const SceneLock lock(path,kind=="studio"?".studio-lock":kind=="world"?".world-lock":".edit-lock");
        const auto original = read(directory / "backup.json");
        const auto staged = read(directory / "staged.json");
        if (read(path) != (revert ? staged : original))
            throw std::runtime_error("revision conflict: scene changed since preview or apply");
        const auto& next = revert ? original : staged;
        validateDocument(path,Json::parse(next),record);
        lock.publish(path, next);
        return {{"transaction", id}, {"status", revert ? "reverted" : "applied"}, {"scene", record.at("scene")},
                {"backup", (directory / "backup.json").lexically_relative(root_).generic_string()}};
    }

    void validateDocument(const fs::path& path,const Json& data,const Json& record) {
        const auto kind=record.value("kind",std::string("survival"));
        if(kind=="survival") { scenario(data); return; }
#ifdef ENGINE_WITH_STUDIO
        if(kind=="studio") { studio::parse(data,path.parent_path()); return; }
        if(kind=="world") { checkedWorld(path,data); return; }
        if(kind=="cell") {
            const auto manifest=resolve(record.at("world").get<std::string>());
            const auto bytes=read(manifest);
            if(Json::parse(bytes).at("streaming")!=record.at("streaming"))
                throw std::runtime_error("streaming configuration changed");
            const auto project=checkedWorld(manifest,Json::parse(bytes));
            const auto coord=cellCoord(record.at("cell"),*project.stream);
            if(cellPath(*project.stream,coord)!=path) throw std::runtime_error("cell path changed");
            ri::CellStream(*project.stream).parse(coord,data);
            return;
        }
#endif
        throw std::runtime_error("unsupported transaction kind");
    }

#ifdef ENGINE_WITH_STUDIO
    Json studioPlay(const Json& args) {
        const auto scene=scenePath(args);
        const auto replay=resolve(args.at("replay").get<std::string>());
        std::unique_ptr<SceneLock> lock;
        Json record;
        if(args.contains("transaction")) {
            const auto directory=transactionDirectory(args.at("transaction").get<std::string>());
            record=Json::parse(read(directory/"record.json"));
            if(record.at("kind")!="studio" || scenePath(record)!=scene)
                throw std::runtime_error("transaction does not belong to this Studio scene");
            lock=std::make_unique<SceneLock>(scene,".studio-lock");
            if(read(scene)!=read(directory/"staged.json"))
                throw std::runtime_error("transaction is not applied to the current scene revision");
        }
        auto result=studioReplay(studio::load(scene),replay,args.value("capture",std::string("none")),record);
        state_=result.at("state");
        return result;
    }

    Json studioReplay(studio::Document doc,const fs::path& replay,const std::string& camera,
                      const Json& record,bool preview=false) {
        if(camera!="none" && camera!="first" && camera!="third")
            throw std::runtime_error("capture must be first, third or none");
        studio::PlaySession session(doc.scene);
        const auto commands=Json::parse(read(replay));
        auto result=studio::playMoves(doc.scene,session,commands);
        if(preview && result.at("checks").empty()) {
            result["ok"]=false;
            result["error"]="replay contains no assertions";
        }
        result["capture"]={{"status",camera=="none"?"skipped":"unavailable"}};
#ifdef ENGINE_WITH_VIDEO
        if(camera!="none") {
            const auto output=resolve(fs::path(".reif-mcp/artifacts")/(newId()+".bmp"));
            fs::create_directories(output.parent_path());
            studio::captureSession(doc,session,output,camera=="first");
            result["capture"]={{"status","saved"},{"file",output.lexically_relative(root_).generic_string()}};
        }
#endif
        if(!record.is_null()) {
            result["sceneRevision"]=doc.revision;
            result["replay"]={{"file",replay.lexically_relative(root_).generic_string()},{"commands",commands}};
            result["edit"]=record;
            if(preview) result["mode"]="preview";
            saveStudioReport(result);
        }
        return result;
    }

    void saveStudioReport(Json& result) {
        const auto output=resolve(fs::path(".reif-mcp/artifacts")/(newId()+".json"));
        result["report"]=output.lexically_relative(root_).generic_string();
        fs::create_directories(output.parent_path());
        write(output,result.dump(2)+"\n");
    }

    Json studioVerify(const Json& args) {
        const auto& cases=args.at("cases");
        if(!cases.is_array() || cases.empty() || cases.size()>8)
            throw std::runtime_error("expected between 1 and 8 replay cases");
        const auto directory=transactionDirectory(args.at("transaction").get<std::string>());
        const auto record=Json::parse(read(directory/"record.json"));
        if(record.at("kind")!="studio")
            throw std::runtime_error("expected a Studio transaction");
        const auto scene=scenePath(record);
        const SceneLock lock(scene,".studio-lock");
        if(read(scene)!=read(directory/"backup.json"))
            throw std::runtime_error("revision conflict: scene no longer matches the preview base");
        const auto doc=studio::load(scene,read(directory/"staged.json"));
        Json results=Json::array();
        std::set<fs::path> paths;
        std::vector<std::pair<fs::path,std::string>> replays;
        for(const auto& test:cases) {
            const auto path=resolve(test.at("replay").get<std::string>());
            if(!paths.insert(path).second) throw std::runtime_error("duplicate replay case");
            replays.emplace_back(path,test.value("capture",std::string("none")));
        }
        bool passed=true;
        for(const auto& [replay,camera]:replays) {
            const auto result=studioReplay(doc,replay,camera,record,true);
            const auto ok=result.at("ok").get<bool>();
            Json summary={{"ok",ok},{"replay",replay.lexically_relative(root_).generic_string()},{"report",result.at("report")},
                          {"checks",result.at("checks").size()},{"capture",result.at("capture")}};
            if(result.contains("error")) summary["error"]=result.at("error");
            results.push_back(std::move(summary));
            passed=passed && ok;
        }
        Json result={{"ok",passed},{"mode","preview"},{"sceneRevision",doc.revision},
                     {"edit",record},{"cases",std::move(results)}};
        saveStudioReport(result);
        return result;
    }

    fs::path scoped(const fs::path& absolute) const {
        return resolve(absolute.lexically_relative(root_));
    }

    fs::path cellPath(const ri::StreamConfig& config,ri::CellCoord coord) const {
        return scoped(config.folder/(std::to_string(coord.x)+"_"+std::to_string(coord.z)+".json"));
    }

    ri::Project checkedWorld(const fs::path& path,const Json& value) const {
        scoped(path.parent_path()/value.at("scene").get<std::string>());
        if(value.contains("animationGraph")) scoped(path.parent_path()/value.at("animationGraph").get<std::string>());
        auto project=ri::parseWorld(path,value);
        if(project.stream) {
            const auto& config=*project.stream;
            const auto canonical=fs::weakly_canonical(config.folder);
            if(canonical!=root_) scoped(config.folder);
            for(int z=config.min.z;z<=config.max.z;++z)
                for(int x=config.min.x;x<=config.max.x;++x) cellPath(config,{x,z});
        }
        return project;
    }

    static ri::CellCoord cellCoord(const Json& value,const ri::StreamConfig& config) {
        if(!value.is_array() || value.size()!=2 || !value[0].is_number_integer() || !value[1].is_number_integer() ||
           value[0]<config.min.x || value[0]>config.max.x || value[1]<config.min.z || value[1]>config.max.z)
            throw std::runtime_error("invalid streaming cell coordinate");
        return {value[0].get<int>(),value[1].get<int>()};
    }

    Json studioPreview(const Json& args) {
        const auto path=scenePath(args);
        const auto before=read(path);
        const auto original=Json::parse(before);
        auto revised=original;
        auto scene=studio::parse(original,path.parent_path());
        const auto& operations=args.at("operations");
        if(!operations.is_array() || operations.empty() || operations.size()>128)
            throw std::runtime_error("expected 1 to 128 Studio operations");
        for(const auto& op:operations) studio::mutate(revised,scene,op);
        studio::parse(revised,path.parent_path());
        if(original==revised) throw std::runtime_error("no effective Studio edit");
        return stage(path,before,revised,Json::diff(original,revised),"studio",{{"operations",operations}});
    }

    Json streamingPreview(const Json& args) {
        const auto manifest=resolve(args.at("world").get<std::string>());
        const auto before=read(manifest);
        const auto original=Json::parse(before);
        const auto project=checkedWorld(manifest,original);
        if(!project.stream) throw std::runtime_error("world has no streaming configuration");
        if(args.contains("radius") && !args.contains("cell") && !args.contains("samples") && !args.contains("pines")) {
            if(!args.at("radius").is_number_integer()) throw std::runtime_error("radius must be an integer");
            auto revised=original;
            revised.at("streaming").at("radius")=args.at("radius");
            checkedWorld(manifest,revised);
            if(revised==original) throw std::runtime_error("no effective streaming edit");
            return stage(manifest,before,revised,Json::diff(original,revised),"world");
        }
        if(args.contains("radius")) throw std::runtime_error("use separate previews for world and cell edits");
        const auto coord=cellCoord(args.at("cell"),*project.stream);
        const auto path=cellPath(*project.stream,coord);
        const auto bytes=read(path);
        const auto cell=Json::parse(bytes);
        auto edited=cell;
        const auto& samples=args.value("samples",Json::array());
        if(!samples.is_array() || samples.size()>128) throw std::runtime_error("invalid sample edits");
        const auto n=project.stream->samples;
        for(const auto& sample:samples) {
            const auto& x=sample.at("x");
            const auto& z=sample.at("z");
            if(!x.is_number_integer() || !z.is_number_integer() || x<=0 || z<=0 || x>=n-1 || z>=n-1)
                throw std::runtime_error("only interior cell samples may be edited; edges are shared");
            edited.at("heights").at(z.get<int>()*n+x.get<int>())=sample.at("height");
        }
        if(args.contains("pines")) edited.at("pines")=args.at("pines");
        ri::CellStream(*project.stream).parse(coord,edited);
        if(edited==cell) throw std::runtime_error("no effective cell edit");
        return stage(path,bytes,edited,Json::diff(cell,edited),"cell",
                     {{"world",args.at("world")},{"cell",args.at("cell")},{"streaming",original.at("streaming")}});
    }

    Json studioValidate(const Json& args) {
        const auto manifest=resolve(args.at("world").get<std::string>());
        auto project=checkedWorld(manifest,Json::parse(read(manifest)));
        Json edit=nullptr;
        if(args.contains("transaction")) {
            const auto directory=transactionDirectory(args.at("transaction").get<std::string>());
            edit=Json::parse(read(directory/"record.json"));
            const auto target=scenePath(edit);
            if(read(target)!=read(directory/"staged.json")) throw std::runtime_error("transaction is not applied");
            const auto kind=edit.at("kind");
            if((kind=="studio" && target!=fs::weakly_canonical(project.source.path)) ||
               (kind=="world" && target!=manifest) ||
               (kind=="cell" && resolve(edit.at("world").get<std::string>())!=manifest) || kind=="survival")
                throw std::runtime_error("transaction is not part of this world");
        }
        ri::World world(std::move(project));
        auto result=ri::replay(world,Json::parse(read(resolve(args.at("replay").get<std::string>()))));
        state_=world.snapshot();
        const auto backend=args.value("backend",std::string("cpu"));
        Json capture={{"status",backend=="none"?"skipped":"unavailable"}};
        const auto folder=resolve(".reif-mcp/artifacts");
        fs::create_directories(folder);
        const auto id=newId();
#ifdef ENGINE_WITH_VIDEO
        if(backend!="none") {
            const auto image=resolve(fs::path(".reif-mcp/artifacts")/(id+".bmp"));
            capture=ri::renderFrame(world,image,backend);
            capture["status"]="saved";
            capture["file"]=image.lexically_relative(root_).generic_string();
        }
#endif
        const auto output=resolve(fs::path(".reif-mcp/artifacts")/(id+".json"));
        Json response={{"ok",result.at("ok")},{"edit",edit},{"replay",result},{"state",state_},{"capture",capture},
                       {"report",output.lexically_relative(root_).generic_string()}};
        write(output,response.dump(2)+"\n");
        return response;
    }
#endif

    Json replay(const std::string& bytes, const fs::path& replayPath, bool capture) {
        const auto data = Json::parse(bytes);
        survival::Session session(scenario(data));
        const auto input = survival::loadReplay(replayPath);
        auto result = survival::runReplay(session, input);
        // Keep assertion failures in the structured result for agent diagnosis.
        state_ = session.snapshot();
        log({{"replay", replayPath.lexically_relative(root_).generic_string()}, {"events", session.events()}});
        Json frame = {{"status", capture ? "unavailable" : "skipped"}};
#ifdef ENGINE_WITH_VIDEO
        if (capture) {
            const auto output = resolve(fs::path(".reif-mcp/artifacts") / (newId() + ".bmp"));
            fs::create_directories(output.parent_path());
            survival::capture(session, output);
            frame = {{"status", "saved"}, {"path", output.lexically_relative(root_).generic_string()}};
        }
#endif
        return {{"replay", result}, {"assertions", input.assertions}, {"capture", frame}, {"state", state_}};
    }

    Json validateStudioSave(const Json& args) {
        const auto save=Json::parse(read(resolve(args.at("save").get<std::string>())));
        if(!save.contains("studioCheckpoint")) throw std::runtime_error("save does not contain Studio gameplay");
        const auto& checks=args.at("checks");
        if(!checks.is_array() || checks.empty() || checks.size()>32)
            throw std::runtime_error("save validation needs 1 to 32 checks");
        auto results=Json::array();
        bool passed=true;
        for(const auto& check:checks) {
            const auto path=check.at("path").get<std::string>();
            if(path.empty() || path.size()>400) throw std::runtime_error("invalid validation path");
            const auto pointer=Json::json_pointer(path);
            const auto exists=save.contains(pointer);
            const auto actual=exists?save.at(pointer):Json(nullptr);
            const bool ok=exists && actual==check.at("equals");
            passed=passed && ok;
            results.push_back({{"path",path},{"expected",check.at("equals")},{"actual",actual},{"ok",ok}});
        }
        Json restart=nullptr;
        if(args.contains("before")) {
            const auto before=Json::parse(read(resolve(args.at("before").get<std::string>())));
            restart=before==save;
            passed=passed && restart==true;
        }
        return {{"ok",passed},{"checks",results},{"restartPreserved",restart},{"revision",save.at("revision")}};
    }

    Json validateQuest(const Json& args) {
        const auto save=Json::parse(read(resolve(args.at("save").get<std::string>())));
        const auto player=args.at("player").get<std::string>();
        const auto& quest=save.at("quest");
        const auto& progress=quest.at("players").at(player);
        const auto& inventory=save.at("players").at(player).at("inventory");
        const auto& defeated=progress.at("defeated");
        const auto& targets=quest.at("targets");
        std::set<std::string> seen;
        bool unique=defeated.is_array();
        for(const auto& value:defeated) {
            const auto id=value.get<std::string>();
            unique=unique && targets.contains(id) && seen.insert(id).second;
        }
        const auto status=progress.at("quest_state").get<std::string>();
        const bool rewarded=progress.at("rewardTaken").get<bool>();
        const bool issued=progress.at("keyDelivered").get<bool>();
        const bool all=!targets.empty() && seen.size()==targets.size();
        Json checks={{"expectedState",status==args.value("expectedState",std::string("completed"))},
                      {"uniqueTargets",unique},
                      {"keyMatchesProgress",inventory.value("quest_key",0)==(issued?1:0)},
                      {"rewardMatchesProgress",inventory.value("quest_reward",0)==(rewarded?1:0)},
                      {"stateMatchesTargets",
                       (status=="not_started" && seen.empty() && !issued && !rewarded) ||
                       (status=="in_progress" && !all && !issued && !rewarded) ||
                       (status=="ready" && all && !rewarded) ||
                       (status=="completed" && all && issued && rewarded && quest.at("gate").at("open")==true)}};
        if(args.contains("before")) {
            const auto before=Json::parse(read(resolve(args.at("before").get<std::string>())));
            checks["restartPreserved"]=before==save;
        }
        if(args.contains("expectedLife")) {
            const auto& life=args.at("expectedLife");
            if(!life.is_number_integer() || life<2 || life>1'000'000)
                throw std::runtime_error("expectedLife must be in [2,1000000]");
            const auto& actor=save.at("players").at(player);
            const auto corpseId=player+"."+std::to_string(life.get<int>()-1);
            const auto& bodies=save.at("bodies");
            bool infectedDeath=false, respawn=false;
            for(const auto& event:save.at("survival").at("events")) {
                if(event.at("player")!=player) continue;
                if(event.at("type")=="death" && event.at("details").value("body",std::string{})==corpseId)
                    infectedDeath=event.at("details").at("cause")=="infected";
                if(infectedDeath && event.at("type")=="respawn" && event.at("details").at("life")==life)
                    respawn=true;
            }
            checks["survivalLife"]=actor.at("life")==life && actor.at("health")>0 && respawn;
            checks["previousCorpseExists"]=bodies.contains(corpseId);
            bool boundItemsAbsent=false;
            if(bodies.contains(corpseId)) {
                const auto& corpseItems=bodies.at(corpseId).at("inventory");
                boundItemsAbsent=corpseItems.value("quest_key",0)==0 && corpseItems.value("quest_reward",0)==0;
            }
            checks["noBoundQuestItemsInCorpse"]=boundItemsAbsent;
        }
        bool ok=true;
        for(const auto& check:checks) ok=ok && check==true;
        return {{"ok",ok},{"checks",checks},{"npc",{{"quest_state",status},{"position",quest.at("npc").at("position")}}},
                {"progress",progress},{"inventory",inventory},{"gate",quest.at("gate")},{"revision",save.at("revision")}};
    }

    Json validateSurvival(const Json& args) {
        const auto save=Json::parse(read(resolve(args.at("save").get<std::string>())));
        const auto name=args.at("player").get<std::string>();
        const auto observer=args.at("observer").get<std::string>();
        const auto& actors=save.at("players");
        const auto& loop=save.at("survival");
        const auto& events=loop.at("events");
        const auto& actor=actors.at(name);
        auto checks=Json::object();
        const std::array<std::string,6> expected{"spawn","loot_collected","needs","infected_hit","death","respawn"};
        std::size_t next=0;
        std::uint64_t prior=0;
        bool ordered=true,deposited=false,observedSpawn=false,observerConsumed=false,infectedDeath=false;
        for(const auto& event:events) {
            const auto seq=event.at("seq").get<std::uint64_t>();
            ordered=ordered && seq>prior;
            prior=seq;
            const auto type=event.at("type");
            if(event.at("player")==observer) {
                if(type=="spawn") observedSpawn=true;
                if(type=="consumed") observerConsumed=true;
            }
            if(event.at("player")!=name) continue;
            if(type=="stash_deposit") deposited=true;
            if(type=="death" && event.at("details").at("cause")=="infected") infectedDeath=true;
            if(next<expected.size() && type==expected[next]) {
                if(type!="needs" || (event.at("details").at("hunger")<100 && event.at("details").at("thirst")<100))
                    ++next;
            }
        }
        checks["orderedLoop"]=ordered && next==expected.size() && infectedDeath;
        checks["twoPlayers"]=name!=observer && actors.contains(observer) && observedSpawn && observerConsumed;
        const auto& inventory=loop.at("stash").at("items");
        checks["stashRetained"]=deposited && inventory.contains(name) && inventory.at(name).value("supply",0)==1;
        checks["corpseRetained"]=save.at("bodies").contains(name+".1");
        checks["respawned"]=actor.at("life")==2 && actor.at("health")>0;
        checks["lootCommitted"]=save.at("items").at("loot.0").at("available")==false;
        if(args.contains("before")) {
            const auto earlier=Json::parse(read(resolve(args.at("before").get<std::string>())));
            checks["restartPreserved"]=earlier==save;
        }
        bool ok=true;
        for(const auto& row:checks) ok=ok && row==true;
        return {{"ok",ok},{"checks",checks},{"revision",save.at("revision")},{"events",events},
                {"players",actors},{"stash",loop.at("stash")},{"bodies",save.at("bodies")}};
    }

    Json report(const Json& args) {
        const auto directory = transactionDirectory(args.at("transaction").get<std::string>());
        const auto record = Json::parse(read(directory / "record.json"));
        const auto path = scenePath(record);
        const SceneLock lock(path);
        const auto bytes = read(path);
        if (bytes != read(directory / "staged.json")) throw std::runtime_error("transaction is not applied");
        auto result = replay(bytes, resolve(args.at("replay").get<std::string>()), true);
        result["edit"] = record;
        result["tests"] = {{"sceneSchema", "passed"}, {"replayAssertions", result.at("replay").at("ok") == true ? "passed" : "failed"}};
        const auto output = resolve(fs::path(".reif-mcp/artifacts") / (newId() + ".json"));
        fs::create_directories(output.parent_path());
        result["report"] = output.lexically_relative(root_).generic_string();
        write(output, result.dump(2) + "\n");
        return result;
    }

    fs::path root_;
    unsigned long serial_ = 0;
    Json logs_ = Json::array();
    Json state_ = nullptr;
};

Json rpc(Service& service, const Json& message) {
    const auto method = message.at("method").get<std::string>();
    if (method == "initialize") {
        const auto requested = message.at("params").at("protocolVersion").get<std::string>();
        const auto protocol = requested == "2024-11-05" || requested == "2025-03-26"
            || requested == "2025-06-18" || requested == "2025-11-25" ? requested : "2025-06-18";
        return {{"protocolVersion", protocol}, {"capabilities", {{"tools", Json::object()}}},
                {"serverInfo", {{"name", "reif-engine"}, {"version", REIF_ENGINE_VERSION}}}};
    }
    if (method == "ping") return Json::object();
    if (method == "tools/list") return {{"tools", tools()}};
    if (method != "tools/call") return nullptr;

    const auto& params = message.at("params");
    const auto name = params.at("name").get<std::string>();
    try {
        const auto result = service.call(name, params.value("arguments", Json::object()));
        service.log({{"tool", name}, {"status", "ok"}});
        return {{"content", Json::array({{{"type", "text"}, {"text", result.dump()}}})},
                {"structuredContent", {{"data", result}}}};
    } catch (const std::exception& error) {
        service.log({{"tool", name}, {"error", error.what()}});
        return {{"content", Json::array({{{"type", "text"}, {"text", error.what()}}})}, {"isError", true}};
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("usage: reifmcp WORKSPACE");
        Service service(argv[1]);
        std::string line;
        while (std::getline(std::cin, line)) {
            Json reply = {{"jsonrpc", "2.0"}, {"id", nullptr}};
            try {
                const auto message = Json::parse(line);
                if (!message.is_object() || message.value("jsonrpc", "") != "2.0" ||
                    !message.contains("method") || !message.at("method").is_string()) {
                    reply["error"] = {{"code", -32600}, {"message", "invalid request"}};
                } else {
                    if (!message.contains("id")) continue;
                    reply["id"] = message.at("id");
                    auto result = rpc(service, message);
                    if (result.is_null()) reply["error"] = {{"code", -32601}, {"message", "method not found"}};
                    else reply["result"] = std::move(result);
                }
            } catch (const Json::parse_error& error) {
                reply["error"] = {{"code", -32700}, {"message", error.what()}};
            } catch (const std::exception& error) {
                reply["error"] = {{"code", -32602}, {"message", error.what()}};
            }
            std::cout << reply.dump() << std::endl;
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
