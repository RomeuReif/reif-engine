#include "survival.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

namespace survival {
namespace {

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.width && a.x + a.width > b.x &&
           a.y < b.y + b.height && a.y + a.height > b.y;
}

Rect reach(Rect rect, int radius) {
    return {rect.x-radius, rect.y-radius, rect.width+2*radius, rect.height+2*radius};
}

} // namespace

Session::Session(Scenario scenario)
    : scenario_(std::move(scenario)), world_(scenario_.scene),
      playerIndex_(std::ranges::find(scenario_.scene.entities, engine::Role::player,
                                    &engine::Entity::role) - scenario_.scene.entities.begin()),
      health_(scenario_.rules.startingHealth), hunger_(scenario_.rules.startingHunger),
      thirst_(scenario_.rules.startingThirst) {}

const Rect& Session::player() const {
    return world_.scene().entities[playerIndex_].bounds;
}

void Session::emit(std::string type, const std::string& id) {
    events_.push_back({{"tick", world_.snapshot().tick}, {"type", std::move(type)}, {"id", id}});
}

void Session::handleInteraction() {
    const auto nearby = reach(player(), 12);
    for (auto& pickup : scenario_.pickups) {
        if (pickup.collected || !overlaps(nearby, pickup.bounds)) continue;
        pickup.collected = true;
        switch (pickup.item) {
            case Item::supply: ++supply_; break;
            case Item::water: ++water_; break;
            case Item::food: ++food_; break;
            case Item::bandage: ++bandage_; break;
        }
        emit("loot_collected", pickup.id);
        return;
    }

    for (const auto& entity : world_.scene().entities) {
        if (entity.role != engine::Role::exit || !overlaps(nearby, entity.bounds)) continue;
        if (supply_ < extractionCost()) {
            emit("extraction_denied", entity.id);
        } else {
            supply_ -= extractionCost();
            won_ = true;
            emit("extracted", entity.id);
        }
        return;
    }
}

void Session::updateThreats() {
    const auto& playerBounds = player();
    const int tick = world_.snapshot().tick;
    for (auto& threat : scenario_.threats) {
        auto& rect = threat.bounds;
        if (!overlaps(reach(rect, scenario_.rules.sightRange), playerBounds)) continue;

        auto canOccupy = [this](const Rect& target) {
            if (target.x < 0 || target.y < 0 ||
                target.x + target.width > world_.scene().width ||
                target.y + target.height > world_.scene().height) return false;
            for (const auto& entity : world_.scene().entities) {
                if (entity.role == engine::Role::solid && overlaps(target, entity.bounds)) {
                    return false;
                }
            }
            return true;
        };

        const int dx = (playerBounds.x + playerBounds.width/2) - (rect.x + rect.width/2);
        const int dy = (playerBounds.y + playerBounds.height/2) - (rect.y + rect.height/2);
        const int speed = scenario_.rules.enemySpeed;
        for (int i = 0; i < speed; ++i) {
            Rect candidate = rect;
            if (i < std::abs(dx)) {
                candidate.x += (dx > 0) - (dx < 0);
                if (canOccupy(candidate)) rect = candidate;
            }
            candidate = rect;
            if (i < std::abs(dy)) {
                candidate.y += (dy > 0) - (dy < 0);
                if (canOccupy(candidate)) rect = candidate;
            }
        }
        if (overlaps(rect, playerBounds) && tick - lastHit_ >= 60) {
            health_ = std::max(0, health_ - scenario_.rules.contactDamage);
            lastHit_ = tick;
            emit("infected_contact", threat.id);
            if (lost()) return;
        }
    }
}

void Session::step(Input input) {
    if (won_ || lost()) return;
    heading_ = (heading_ + input.turn + 360) % 360;
    // A projeção para oito direções deixa a simulação inteira em coordenadas inteiras.
    constexpr std::array<int, 8> dirX{1, 1, 0, -1, -1, -1, 0, 1};
    constexpr std::array<int, 8> dirY{0, 1, 1, 1, 0, -1, -1, -1};
    const auto way = static_cast<std::size_t>(((heading_ + 22) / 45) % 8);
    const auto side = (way + 2) % 8;
    const int dx = input.forward * dirX[way] + input.sideways * dirX[side];
    const int dy = input.forward * dirY[way] + input.sideways * dirY[side];
    world_.step({dx < 0, dx > 0, dy < 0, dy > 0});

    if (input.drink && water_ > 0) {
        --water_; thirst_ = std::min(100, thirst_ + 45); emit("water_used");
    }
    if (input.eat && food_ > 0) {
        --food_; hunger_ = std::min(100, hunger_ + 40); emit("food_used");
    }
    if (input.useBandage && bandage_ > 0) {
        --bandage_; health_ = std::min(100, health_ + 25); emit("bandage_used");
    }
    if (input.interact) handleInteraction();
    if (won_) return;

    if (world_.snapshot().tick % scenario_.rules.drainEvery == 0) {
        hunger_ = std::max(0, hunger_ - 1);
        thirst_ = std::max(0, thirst_ - 2);
        if (hunger_ == 0 || thirst_ == 0) health_ = std::max(0, health_ - 2);
    }
    if (!lost()) updateThreats();
    if (lost()) emit("died");
}

Json Session::snapshot() const {
    auto state = engine::describe(world_.snapshot());
    state.update({{"health", health_}, {"hunger", hunger_}, {"thirst", thirst_},
                  {"supply", supply_}, {"water", water_}, {"food", food_},
                  {"bandage", bandage_}, {"heading", heading_}, {"extracted", won_},
                  {"dead", lost()}});
    return state;
}

Json runReplay(Session& session, const Replay& replay,
               const std::function<void(const Session&)>& observe) {
    if (observe) observe(session);
    for (const auto& segment : replay.steps) {
        for (int tick = 0; tick < segment.ticks; ++tick) {
            auto input = segment.input;
            if (tick > 0) input.interact = input.drink = input.eat = input.useBandage = false;
            session.step(input);
            if (observe) observe(session);
            if (session.won() || session.lost()) break;
        }
        if (session.won() || session.lost()) break;
    }
    const auto state = session.snapshot();
    auto actualEvents = Json::array();
    for (const auto& event : session.events()) actualEvents.push_back(event.at("type"));
    auto errors = Json::array();
    for (const auto& [field, expected] : replay.assertions.items()) {
        if (field == "events") {
            if (actualEvents != expected) {
                errors.push_back({{"field", field}, {"expected", expected}, {"actual", actualEvents}});
            }
        } else if (!state.contains(field) || state.at(field) != expected) {
            errors.push_back({{"field", field}, {"expected", expected},
                              {"actual", state.contains(field) ? state.at(field) : Json(nullptr)}});
        }
    }
    return {{"ok", errors.empty()}, {"errors", errors}, {"state", state},
            {"events", session.events()}};
}

} // namespace survival
