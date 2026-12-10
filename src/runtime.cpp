#include "runtime.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace engine {
namespace {

using nlohmann::json;

[[noreturn]] void invalid(const std::string& field, const std::string& explanation) {
    throw std::runtime_error(field + ": " + explanation);
}

json readJson(const std::filesystem::path& path) {
    std::ifstream stream(path);
    if (!stream) {
        invalid(path.string(), "cannot open JSON file");
    }
    return json::parse(stream);
}

int integer(const json& value, const std::string& field, int min, int max) {
    if (!value.is_number_integer() || value < min || value > max) {
        invalid(field, "expected integer in [" + std::to_string(min) +
                        ", " + std::to_string(max) + "]");
    }
    return value.get<int>();
}

std::string identifier(const json& value, const std::string& field) {
    if (!value.is_string() || value.get_ref<const std::string&>().empty()) {
        invalid(field, "expected non-empty string");
    }
    return value.get<std::string>();
}

Role roleFromName(const std::string& name) {
    if (name == "player") return Role::player;
    if (name == "solid") return Role::solid;
    if (name == "exit") return Role::exit;
    invalid("role", "unknown role " + name);
}

const char* nameOf(Role role) {
    switch (role) {
        case Role::player: return "player";
        case Role::solid: return "solid";
        case Role::exit: return "exit";
    }
    throw std::logic_error("unrecognized entity role");
}

bool overlap(int firstStart, int firstSize, int secondStart, int secondSize) {
    return firstStart < secondStart + secondSize && secondStart < firstStart + firstSize;
}

bool overlap(const Rect& a, const Rect& b) {
    return overlap(a.x, a.width, b.x, b.width) && overlap(a.y, a.height, b.y, b.height);
}

// Limita o deslocamento ao primeiro obstáculo no eixo, inclusive em passos
// maiores do que a espessura da parede.
int moveAxis(Rect& player, const Scene& scene, int delta, bool horizontal) {
    const int start = horizontal ? player.x : player.y;
    const int extent = horizontal ? player.width : player.height;
    const int sceneExtent = horizontal ? scene.width : scene.height;
    int target = std::clamp(start + delta, 0, sceneExtent - extent);

    for (const auto& entity : scene.entities) {
        if (entity.role != Role::solid) continue;
        const auto& wall = entity.bounds;
        const bool aligned = horizontal
            ? overlap(player.y, player.height, wall.y, wall.height)
            : overlap(player.x, player.width, wall.x, wall.width);
        if (!aligned) continue;
        const int nearEdge = horizontal ? wall.x : wall.y;
        const int farEdge = nearEdge + (horizontal ? wall.width : wall.height);
        if (delta > 0 && start + extent <= nearEdge) {
            target = std::min(target, nearEdge - extent);
        }
        if (delta < 0 && start >= farEdge) {
            target = std::max(target, farEdge);
        }
    }

    if (horizontal) player.x = target;
    else player.y = target;
    return target - start;
}

} // namespace

Scene loadScene(const std::filesystem::path& path) {
    return parseScene(readJson(path));
}

Scene parseScene(const nlohmann::json& data) {
    integer(data.at("schemaVersion"), "schemaVersion", 1, 1);

    Scene scene{
        identifier(data.at("id"), "id"),
        integer(data.at("width"), "width", 64, 4096),
        integer(data.at("height"), "height", 64, 4096),
        integer(data.at("movementPerTick"), "movementPerTick", 1, 64),
        {}
    };

    const auto& objects = data.at("entities");
    if (!objects.is_array() || objects.size() > 4096) {
        invalid("entities", "expected array with up to 4096 entries");
    }
    std::unordered_set<std::string> ids;
    std::size_t playerCount = 0;
    for (const auto& object : objects) {
        const auto id = identifier(object.at("id"), "entities.id");
        if (!ids.insert(id).second) invalid("entities.id", "duplicate ID " + id);
        const auto role = roleFromName(identifier(object.at("role"), id + ".role"));
        const int width = integer(object.at("width"), id + ".width", 1, scene.width);
        const int height = integer(object.at("height"), id + ".height", 1, scene.height);
        scene.entities.push_back({
            id, role, {
                integer(object.at("x"), id + ".x", 0, scene.width - width),
                integer(object.at("y"), id + ".y", 0, scene.height - height),
                width, height
            }
        });
        if (role == Role::player) ++playerCount;
    }
    if (playerCount != 1) invalid("entities", "expected exactly one player");
    const auto player = std::ranges::find(scene.entities, Role::player, &Entity::role);
    for (const auto& entity : scene.entities) {
        if (entity.role == Role::solid && overlap(player->bounds, entity.bounds)) {
            invalid(player->id, "starts inside " + entity.id);
        }
    }
    return scene;
}

Replay loadReplay(const std::filesystem::path& path) {
    const auto data = readJson(path);
    integer(data.at("schemaVersion"), "schemaVersion", 1, 1);
    Replay replay;
    const auto& steps = data.at("steps");
    if (!steps.is_array() || steps.empty()) invalid("steps", "expected non-empty array");

    int totalTicks = 0;
    for (const auto& step : steps) {
        const int ticks = integer(step.at("ticks"), "steps.ticks", 1, 36000 - totalTicks);
        totalTicks += ticks;
        Actions actions;
        const auto& names = step.at("actions");
        if (!names.is_array()) invalid("steps.actions", "expected array");
        for (const auto& name : names) {
            const auto action = identifier(name, "steps.actions");
            if (action == "left") actions.left = true;
            else if (action == "right") actions.right = true;
            else if (action == "up") actions.up = true;
            else if (action == "down") actions.down = true;
            else invalid("steps.actions", "unknown action " + action);
        }
        replay.steps.push_back({ticks, actions});
    }

    const auto& expected = data.at("expected");
    replay.expected = {
        integer(expected.at("tick"), "expected.tick", totalTicks, totalTicks),
        integer(expected.at("x"), "expected.x", 0, 4096),
        integer(expected.at("y"), "expected.y", 0, 4096),
        integer(expected.at("collisionTicks"), "expected.collisionTicks", 0, totalTicks),
        expected.at("reachedExit").get<bool>()
    };
    return replay;
}

World::World(Scene scene) : scene_(std::move(scene)) {
    const auto found = std::ranges::find(scene_.entities, Role::player, &Entity::role);
    if (found == scene_.entities.end()) throw std::invalid_argument("scene has no player");
    player_ = static_cast<std::size_t>(found - scene_.entities.begin());
    snapshot_.x = found->bounds.x;
    snapshot_.y = found->bounds.y;
}

void World::step(Actions actions) {
    auto& player = scene_.entities[player_].bounds;
    const int dx = (int(actions.right) - int(actions.left)) * scene_.speed;
    const int dy = (int(actions.down) - int(actions.up)) * scene_.speed;
    // A ordem dos eixos é parte das regras da simulação e vale nos dois modos.
    const int movedX = moveAxis(player, scene_, dx, true);
    const int movedY = moveAxis(player, scene_, dy, false);
    ++snapshot_.tick;
    snapshot_.x = player.x;
    snapshot_.y = player.y;
    if (movedX != dx || movedY != dy) ++snapshot_.collisionTicks;
    snapshot_.reachedExit = snapshot_.reachedExit ||
        std::ranges::any_of(scene_.entities, [&player](const Entity& entity) {
            return entity.role == Role::exit && overlap(player, entity.bounds);
        });
}

json describe(const Scene& scene) {
    auto entities = json::array();
    for (const auto& entity : scene.entities) {
        const auto& [x, y, width, height] = entity.bounds;
        entities.push_back({{"id", entity.id}, {"role", nameOf(entity.role)},
                            {"x", x}, {"y", y}, {"width", width}, {"height", height}});
    }
    return {{"schemaVersion", 1}, {"id", scene.id}, {"width", scene.width},
            {"height", scene.height}, {"movementPerTick", scene.speed},
            {"ticksPerSecond", ticksPerSecond}, {"entities", entities}};
}

json describe(const Snapshot& state) {
    return {{"tick", state.tick}, {"x", state.x}, {"y", state.y},
            {"collisionTicks", state.collisionTicks}, {"reachedExit", state.reachedExit}};
}

} // namespace engine
