#pragma once

#include "level.hpp"
#include <optional>

namespace reif::net {
class SurvivalLoop {
public:
    explicit SurvivalLoop(const Level& level, const studio::Json& settings);
    void seed(studio::Json& state) const;
    void spawn(studio::Json& state,const std::string& name,studio::Vec start,bool respawn) const;
    void collect(studio::Json& state,const std::string& name,const std::string& item) const;
    bool step(studio::Json& state,const std::vector<std::string>& active) const;
    std::optional<std::string> action(studio::Json& next,const std::string& name,
                                      const studio::Json& request) const;
    void damage(studio::Json& state,const std::string& name,int amount,const std::string& cause) const;
private:
    void record(studio::Json& state,const std::string& event,const std::string& actor,
                const studio::Json& details=studio::Json::object()) const;
    const Level& level_;
    studio::Vec stash_, infected_;
    int drainEvery_, hungerDrain_, thirstDrain_, attackEvery_, respawnTicks_, damage_;
};
}
