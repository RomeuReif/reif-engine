#pragma once

#include "level.hpp"

namespace reif::net {
class Quest {
public:
    explicit Quest(const Level& level);
    struct Action { bool accepted, changed; std::string feedback; };
    void seed(studio::Json& save) const;
    void validate(const studio::Json& save) const;
    static studio::Json extractBoundItems(studio::Json& inventory);
    static bool gateClosed(const studio::Json& state);
    void addPlayer(studio::Json& save,const std::string& name) const;
    Action interact(studio::Json& save,const std::string& name,const std::string& target) const;
private:
    const Level& level_;
    studio::Json definition_;
};
}
