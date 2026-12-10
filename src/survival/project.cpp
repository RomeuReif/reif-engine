#include "survival.hpp"

#include <array>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <unordered_set>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace survival {
namespace {

const std::array<const char*, 8> ruleNames{
    "extractionCost", "drainEvery", "enemySpeed", "sightRange", "contactDamage",
    "startingHealth", "startingHunger", "startingThirst"
};

std::string readText(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    std::ostringstream contents;
    contents << file.rdbuf();
    if (file.bad()) throw std::runtime_error("cannot read " + path.string());
    return contents.str();
}

std::string revisionOf(const std::string& text) {
    // Token de revisão para detectar alterações locais durante uma edição.
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : text) hash = (hash ^ byte) * 1099511628211ull;
    std::ostringstream result;
    result << std::hex << std::setw(16) << std::setfill('0') << hash;
    return result.str();
}

int integer(const Json& object, const std::string& field, int min, int max) {
    const auto& value = object.at(field);
    if (!value.is_number_integer() || value < min || value > max) {
        throw std::runtime_error(field + " must be an integer in [" +
                                 std::to_string(min) + ", " + std::to_string(max) + "]");
    }
    return value.get<int>();
}

Rect bounds(const Json& object, const engine::Scene& scene) {
    const int width = integer(object, "width", 1, scene.width);
    const int height = integer(object, "height", 1, scene.height);
    return {integer(object, "x", 0, scene.width-width),
            integer(object, "y", 0, scene.height-height), width, height};
}

Item parseItem(const std::string& item) {
    if (item == "supply") return Item::supply;
    if (item == "water") return Item::water;
    if (item == "food") return Item::food;
    if (item == "bandage") return Item::bandage;
    throw std::runtime_error("unknown loot item: " + item);
}

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x+b.width && a.x+a.width > b.x &&
           a.y < b.y+b.height && a.y+a.height > b.y;
}

class SceneLock {
public:
    explicit SceneLock(const fs::path& scene) : directory_(scene) {
        directory_ += ".edit-lock";
        if (!fs::create_directory(directory_)) {
            throw std::runtime_error("scene already has an active edit lock");
        }
    }

    ~SceneLock() {
        std::error_code error;
        fs::remove_all(directory_, error);
    }

    SceneLock(const SceneLock&) = delete;
    SceneLock& operator=(const SceneLock&) = delete;
    fs::path stagedPath() const { return directory_ / "scene.json"; }

private:
    fs::path directory_;
};

void publish(const fs::path& staged, const fs::path& target) {
#ifdef _WIN32
    if (!MoveFileExW(staged.c_str(), target.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        throw std::runtime_error("cannot publish scene, Windows error " + std::to_string(GetLastError()));
    }
#else
    fs::rename(staged, target);
#endif
}

Json edit(const fs::path& path, const Json& patch, const SceneLock* lock) {
    const auto current = loadDocument(path);
    if (patch.at("baseRevision") != current.revision) {
        return {{"ok", false}, {"code", "REVISION_CONFLICT"}, {"revision", current.revision}};
    }
    integer(patch, "schemaVersion", 1, 1);
    const auto& operations = patch.at("operations");
    if (!operations.is_array() || operations.empty() || operations.size() > ruleNames.size()) {
        throw std::runtime_error("expected one to eight operations");
    }
    auto next = current.data;
    auto changes = Json::array();
    std::unordered_set<std::string> edited;
    for (const auto& operation : operations) {
        if (operation.at("op") != "setRule") throw std::runtime_error("unknown patch operation");
        const auto key = operation.at("key").get<std::string>();
        if (std::ranges::find(ruleNames, key) == ruleNames.end() || !edited.insert(key).second) {
            throw std::runtime_error("unknown or repeated rule: " + key);
        }
        auto& field = next.at("survival").at("rules").at(key);
        changes.push_back({{"key", key}, {"before", field}, {"after", operation.at("value")}});
        field = operation.at("value");
    }
    parseScenario(next, current.scenario.scene);
    const auto output = next.dump(2) + "\n";
    if (lock) {
        const auto file = lock->stagedPath();
        std::ofstream stream(file, std::ios::binary);
        stream.exceptions(std::ios::failbit | std::ios::badbit);
        stream << output;
        stream.close();
        if (loadDocument(path).revision != current.revision) {
            return {{"ok", false}, {"code", "REVISION_CONFLICT"},
                    {"revision", loadDocument(path).revision}};
        }
        publish(file, path);
    }
    return {{"ok", true}, {"applied", lock != nullptr}, {"revisionBefore", current.revision},
            {"revisionAfter", revisionOf(output)}, {"changes", changes}};
}

} // namespace

Scenario parseScenario(const Json& data, engine::Scene scene) {
    const auto& section = data.at("survival");
    const auto& rules = section.at("rules");
    Scenario result{std::move(scene), {
        integer(rules, "extractionCost", 1, 64),
        integer(rules, "drainEvery", 1, 36000),
        integer(rules, "enemySpeed", 0, 8),
        integer(rules, "sightRange", 0, 4096),
        integer(rules, "contactDamage", 1, 100),
        integer(rules, "startingHealth", 1, 100),
        integer(rules, "startingHunger", 0, 100),
        integer(rules, "startingThirst", 0, 100)
    }, {}, {}};

    std::unordered_set<std::string> ids;
    bool hasExit = false;
    for (const auto& entity : result.scene.entities) {
        ids.insert(entity.id);
        hasExit = hasExit || entity.role == engine::Role::exit;
    }
    if (!hasExit) throw std::runtime_error("survival scene requires an exit");
    auto check = [&](const Json& object) {
        const auto id = object.at("id").get<std::string>();
        if (id.empty() || !ids.insert(id).second) throw std::runtime_error("invalid or duplicate ID: " + id);
        const auto rect = bounds(object, result.scene);
        for (const auto& entity : result.scene.entities) {
            if (entity.role == engine::Role::solid && overlaps(rect, entity.bounds)) {
                throw std::runtime_error(id + " starts inside a wall");
            }
        }
        return std::pair{id, rect};
    };

    int supplies = 0;
    const auto& pickups = section.at("pickups");
    if (!pickups.is_array() || pickups.size() > 256) throw std::runtime_error("invalid pickup list");
    for (const auto& pickup : pickups) {
        const auto [id, rect] = check(pickup);
        const auto item = parseItem(pickup.at("item").get<std::string>());
        if (item == Item::supply) ++supplies;
        result.pickups.push_back({id, item, rect});
    }
    if (supplies < result.rules.extractionCost) {
        throw std::runtime_error("extractionCost exceeds the supply count");
    }
    const auto& threats = section.at("threats");
    if (!threats.is_array() || threats.size() > 64) throw std::runtime_error("invalid threat list");
    for (const auto& threat : threats) {
        const auto [id, rect] = check(threat);
        result.threats.push_back({id, rect});
    }
    return result;
}

Document loadDocument(const fs::path& path) {
    const auto bytes = readText(path);
    auto data = Json::parse(bytes);
    auto scenario = parseScenario(data, engine::parseScene(data));
    return {path, revisionOf(bytes), std::move(data), std::move(scenario)};
}

Json inspect(const Document& doc) {
    auto data = engine::describe(doc.scenario.scene);
    data["revision"] = doc.revision;
    data["survival"] = doc.data.at("survival");
    return data;
}

Replay loadReplay(const fs::path& path) {
    const auto data = Json::parse(readText(path));
    integer(data, "schemaVersion", 1, 1);
    Replay replay{{}, data.at("assert")};
    const auto& steps = data.at("steps");
    if (!steps.is_array() || steps.empty() || !replay.assertions.is_object() ||
        replay.assertions.empty()) throw std::runtime_error("replay requires steps and assertions");
    int total = 0;
    for (const auto& step : steps) {
        const auto ticks = integer(step, "ticks", 1, 36000-total);
        total += ticks;
        Input input;
        if (step.contains("forward")) input.forward = integer(step, "forward", -1, 1);
        if (step.contains("sideways")) input.sideways = integer(step, "sideways", -1, 1);
        if (step.contains("turn")) input.turn = integer(step, "turn", -180, 180);
        input.interact = step.value("interact", false);
        input.drink = step.value("drink", false);
        input.eat = step.value("eat", false);
        input.useBandage = step.value("bandage", false);
        replay.steps.push_back({input, ticks});
    }
    return replay;
}

Json editRule(const fs::path& path, const fs::path& patch, bool apply) {
    const auto document = Json::parse(readText(patch));
    if (!apply) return edit(path, document, nullptr);
    if (fs::is_symlink(path)) throw std::runtime_error("edit requires a regular scene path");
    const SceneLock lock(path);
    return edit(path, document, &lock);
}

} // namespace survival
