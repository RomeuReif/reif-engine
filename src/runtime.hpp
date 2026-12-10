#pragma once

#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace engine {

enum class Role { player, solid, exit };

struct Rect {
    int x, y, width, height;
};

struct Entity {
    std::string id;
    Role role;
    Rect bounds;
};

struct Scene {
    std::string id;
    int width, height;
    int speed;
    std::vector<Entity> entities;
};

struct Actions {
    bool left{}, right{}, up{}, down{};
};

struct ReplayStep {
    int ticks;
    Actions actions;
};

struct Snapshot {
    int tick{};
    int x{}, y{};
    int collisionTicks{};
    bool reachedExit{};
    bool operator==(const Snapshot&) const = default;
};

struct Replay {
    std::vector<ReplayStep> steps;
    Snapshot expected;
};

class World {
public:
    explicit World(Scene scene);
    void step(Actions actions);
    const Scene& scene() const { return scene_; }
    const Snapshot& snapshot() const { return snapshot_; }

private:
    Scene scene_;
    std::size_t player_;
    Snapshot snapshot_{};
};

inline constexpr int ticksPerSecond = 60;

Scene loadScene(const std::filesystem::path& path);
Scene parseScene(const nlohmann::json& data);
Replay loadReplay(const std::filesystem::path& path);
nlohmann::json describe(const Scene& scene);
nlohmann::json describe(const Snapshot& snapshot);

} // namespace engine
