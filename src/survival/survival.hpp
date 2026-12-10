#pragma once

#include "runtime.hpp"

#include <nlohmann/json.hpp>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace survival {

using Json = nlohmann::json;
using engine::Rect;
namespace fs = std::filesystem;

enum class Item { supply, water, food, bandage };

struct Pickup {
    std::string id;
    Item item;
    Rect bounds;
    bool collected = false;
};

struct Threat {
    std::string id;
    Rect bounds;
};

struct Rules {
    int extractionCost, drainEvery, enemySpeed, sightRange, contactDamage;
    int startingHealth, startingHunger, startingThirst;
};

struct Scenario {
    engine::Scene scene;
    Rules rules;
    std::vector<Pickup> pickups;
    std::vector<Threat> threats;
};

struct Input {
    int forward = 0, sideways = 0, turn = 0;
    bool interact = false, useBandage = false, drink = false, eat = false;
};

struct Step {
    Input input;
    int ticks;
};

struct Replay {
    std::vector<Step> steps;
    Json assertions;
};

struct Document {
    fs::path path;
    std::string revision;
    Json data;
    Scenario scenario;
};

Document loadDocument(const fs::path& path);
Scenario parseScenario(const Json& data, engine::Scene scene);
Replay loadReplay(const fs::path& path);
Json editRule(const fs::path& path, const fs::path& patch, bool apply);
Json inspect(const Document& document);

class Session {
public:
    explicit Session(Scenario scenario);
    void step(Input input);
    Json snapshot() const;
    const engine::World& world() const { return world_; }
    const Scenario& scenario() const { return scenario_; }
    const Json& events() const { return events_; }
    const Rect& player() const;
    int heading() const { return heading_; }
    int health() const { return health_; }
    int supply() const { return supply_; }
    int extractionCost() const { return scenario_.rules.extractionCost; }
    bool won() const { return won_; }
    bool lost() const { return health_ <= 0; }

private:
    void emit(std::string type, const std::string& id = {});
    void handleInteraction();
    void updateThreats();

    Scenario scenario_;
    engine::World world_;
    std::size_t playerIndex_;
    int heading_ = 0, health_, hunger_, thirst_;
    int supply_ = 0, water_ = 0, food_ = 0, bandage_ = 0;
    int lastHit_ = -60;
    bool won_ = false;
    Json events_ = Json::array();
};

Json runReplay(Session& session, const Replay& replay,
               const std::function<void(const Session&)>& observe = {});
void play(Session& session);
void capture(const Session& session, const fs::path& path);

} // namespace survival
