#pragma once

#include "world.hpp"
#include "../network/level.hpp"

namespace ri {
struct ReplicaObject {
    std::string id;
    Transform transform;
    std::optional<studio::Mesh> avatar;
    Vec halfExtents;
    studio::Color color;
};

class MultiplayerClient {
public:
    MultiplayerClient(World& world,const fs::path& map,std::string host,unsigned port,std::string player);
    ~MultiplayerClient();
    MultiplayerClient(const MultiplayerClient&)=delete;
    MultiplayerClient& operator=(const MultiplayerClient&)=delete;

    Json state();
    Json input(Vec direction,bool sprint);
    Json collect(const std::string& item="loot.0");
    Json collectNearby();
    Json stash(const std::string& direction,const std::string& item);
    Json consume(const std::string& item);
    Json respawn();
    Json fortify();
    Json quest(const std::string& target);
    Json questNearby();
    Json studioUse(const std::string& target);
    Json studioUseNearby();
    const Json& snapshot() const { return snapshot_; }
    const std::vector<ReplicaObject>& objects() const { return objects_; }
    const std::string& player() const { return player_; }
private:
    Json send(Json message);
    void present(const Json& state);

    World& world_;
    reif::net::Level level_;
    std::string host_,player_,token_;
    unsigned port_;
    std::uint64_t sequence_=0, priorTick_=0;
    Json snapshot_;
    std::vector<ReplicaObject> objects_;
    std::unordered_map<std::string,Animator> animators_;
};

void multiplayerReplay(World& world,MultiplayerClient& client);
}
