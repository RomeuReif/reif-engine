#pragma once

#include "../studio/studio.hpp"
#include <functional>
#include <optional>

namespace ri {
struct Transform;

class SceneEffects {
public:
    using Ground = std::function<std::optional<float>(float, float)>;
    using Vec = studio::Vec;
    void face(const studio::Json& weights);
    void place(Vec origin, const Ground& ground);
    void fall(const studio::Scene& scene, const studio::Skinned& skin, const Transform& root, Vec velocity);
    void step(float dt, const Ground& ground);
    std::vector<Vec> deform(const studio::Scene& scene, const studio::Skinned& skin, const Transform& root) const;
    std::optional<float> waterHeight(float x, float z) const;
    studio::Json inspect() const;
    bool ragdollActive() const { return !ragdoll_.points.empty(); }
    const studio::Mesh& cloth() const { return cloth_; }
    const studio::Mesh& water() const { return water_; }

private:
    struct Link { int a, b; float length; };
    struct Solver {
        std::vector<Vec> points, previous;
        std::vector<Link> links;
        void link(int a, int b);
        void step(float dt, int pinned, const std::function<Vec(Vec)>& acceleration, const Ground& ground);
        float error() const;
    };
    Solver ragdoll_, fabric_;
    std::vector<Vec> restJoints_, restVertices_;
    studio::Mesh cloth_, water_;
    Vec pond_;
    float time_ = 0, smile_ = 0, blink_ = 0, jaw_ = 0;
};

struct CpuProfile {
    using Values = std::array<double, 4>;
    void sample(Values milliseconds);
    studio::Json inspect() const;
private:
    Values latest_{}, sum_{}, peak_{};
    std::uint64_t frames_ = 0;
};
}
