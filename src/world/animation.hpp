#pragma once
#include "../studio/studio.hpp"
#include <functional>
#include <optional>

namespace ri {
struct Transform;
struct MotionGraph {
    float idleThreshold=.22f, runThreshold=4.05f;
    float walkBlendEnd=2.45f, runBlendStart=3.f, runBlendEnd=5.25f;
    std::array<studio::Vec,2> handTargets{{{.31f,1.37f,.37f},{-.31f,1.37f,.37f}}};
};
class Animator {
public:
    explicit Animator(MotionGraph graph={}):graph_(graph) {}
    void step(const studio::Scene& scene,const Transform& root,float speed,
              float dt,const std::function<std::optional<float>(float,float)>& ground);
    void reach(bool active) { reaching_=active; }
    studio::Json inspect() const;
    const studio::Skinned& skin() const { return skin_; }
private:
    MotionGraph graph_;
    std::string state_="idle";
    std::array<float,3> weights_{1,0,0};
    std::array<float,2> footError_{}, handError_{};
    std::array<bool,2> planted_{};
    std::array<std::optional<studio::Vec>,2> anchors_;
    studio::Skinned skin_;
    int transitions_=0, samples_=0, feetSamples_=0, handsSamples_=0;
    float phase_=0, filteredSpeed_=0, reachWeight_=0, maxFoot_=0, maxHand_=0;
    bool reaching_=false;
};
}
