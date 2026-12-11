#pragma once
#include "level.hpp"

namespace reif::net {
class StudioGameplay {
public:
    explicit StudioGameplay(const Level& level);
    struct InteractionResult {
        std::string event;
        studio::Json diagnostic;
    };
    InteractionResult interact(studio::Json& players,const std::string& player,const std::string& target);
    studio::Vec move(studio::Vec from,studio::Vec delta);
    void advance();
    studio::Json checkpoint() const;
    void restore(const studio::Json& value);
    studio::Json snapshot() const;
private:
    studio::Scene scene_;
    studio::PlaySession play_;
};
}
