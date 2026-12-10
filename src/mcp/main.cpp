#include "survival/survival.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>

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
    explicit SceneLock(const fs::path& scene) : directory_(scene) {
        directory_ += ".edit-lock";
        if (!fs::create_directory(directory_)) throw std::runtime_error("scene is locked");
    }

    ~SceneLock() {
        std::error_code error;
        fs::remove_all(directory_, error);
    }

    SceneLock(const SceneLock&) = delete;
    SceneLock& operator=(const SceneLock&) = delete;

    void publish(const fs::path& scene, const std::string& bytes) const {
        const auto staged = directory_ / "scene.tmp";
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
    return Json::array({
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
        const auto id = newId();
        const auto directory = transactionDirectory(id);
        fs::create_directories(directory.parent_path());
        if (!fs::create_directory(directory)) throw std::runtime_error("transaction already exists");
        write(directory / "backup.json", before);
        write(directory / "staged.json", revised.dump(2) + "\n");
        const Json record = {{"transaction", id}, {"scene", path.lexically_relative(root_).generic_string()},
                             {"diff", diff}};
        write(directory / "record.json", record.dump(2) + "\n");
        return record;
    }

    Json change(const Json& args, bool revert) {
        const auto id = args.at("transaction").get<std::string>();
        const auto directory = transactionDirectory(id);
        const auto record = Json::parse(read(directory / "record.json"));
        const auto path = scenePath(record);
        const SceneLock lock(path);
        const auto original = read(directory / "backup.json");
        const auto staged = read(directory / "staged.json");
        if (read(path) != (revert ? staged : original))
            throw std::runtime_error("revision conflict: scene changed since preview or apply");
        const auto& next = revert ? original : staged;
        scenario(Json::parse(next));
        lock.publish(path, next);
        return {{"transaction", id}, {"status", revert ? "reverted" : "applied"}, {"scene", record.at("scene")},
                {"backup", (directory / "backup.json").lexically_relative(root_).generic_string()}};
    }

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
