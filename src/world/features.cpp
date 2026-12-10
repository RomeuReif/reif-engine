#include "world.hpp"

#include <algorithm>
#include <stdexcept>

namespace ri {
namespace {
constexpr int clothWidth = 9, clothHeight = 7, waterSize = 21;
constexpr float waterRadius = 2.1f;

float length(Vec v) { return std::sqrt(dot(v, v)); }

Vec inverse(Rotation rotation, Vec point) {
    return {dot(point, rotation.x), dot(point, rotation.y), dot(point, rotation.z)};
}

Vec rotateBetween(Vec point, Vec original, Vec moved) {
    const auto from = unit(original), to = unit(moved);
    const auto axis = cross(from, to);
    const float cosine = std::clamp(dot(from, to), -1.f, 1.f);
    if (cosine > .99999f || length(from) < .5f || length(to) < .5f) return point;
    if (cosine < -.99999f) {
        const auto perpendicular = unit(cross(from, std::abs(from.x) < .9f ? Vec{1,0,0} : Vec{0,1,0}));
        return perpendicular * (2 * dot(perpendicular, point)) - point;
    }
    return point + cross(axis, point) + cross(axis, cross(axis, point)) * (1.f / (1.f + cosine));
}

void faces(studio::Mesh& mesh, int width, int rows, studio::Color a, studio::Color b) {
    for (int z = 0; z < rows - 1; ++z) {
        for (int x = 0; x < width - 1; ++x) {
            const auto vertex = z * width + x;
            const auto color = (x / 2 + z / 2) % 2 ? a : b;
            mesh.faces.push_back({{vertex, vertex + width, vertex + 1}, color});
            mesh.faces.push_back({{vertex + 1, vertex + width, vertex + width + 1}, color});
        }
    }
}

float deformation(float value, float center, float width) {
    return std::max(0.f, 1.f - std::abs(value - center) / width);
}
}

void SceneEffects::Solver::link(int a, int b) {
    const auto distance = length(points[b] - points[a]);
    if (distance > 1e-5f) links.push_back({a, b, distance});
}

void SceneEffects::Solver::step(float dt, int pinned, const std::function<Vec(Vec)>& acceleration,
                                const Ground& ground) {
    for (std::size_t i = pinned; i < points.size(); ++i) {
        const auto old = points[i];
        points[i] = old + (old - previous[i]) * .986f + acceleration(old) * (dt * dt);
        previous[i] = old;
    }
    for (int iteration = 0; iteration < 10; ++iteration) {
        for (const auto& link : links) {
            const auto delta = points[link.b] - points[link.a];
            const auto current = length(delta);
            if (current < 1e-6f) continue;
            const float w1 = link.a >= pinned, w2 = link.b >= pinned;
            if (w1 + w2 < .5f) continue;
            const auto correction = delta * ((current - link.length) / (current * (w1 + w2)));
            points[link.a] = points[link.a] + correction * w1;
            points[link.b] = points[link.b] - correction * w2;
        }
        for (std::size_t i = pinned; i < points.size(); ++i) {
            auto& p = points[i];
            if (const auto elevation = ground(p.x, p.z); elevation && p.y < *elevation + .075f) {
                p.y = *elevation + .075f;
                previous[i] = {previous[i].x * .65f + p.x * .35f, p.y, previous[i].z * .65f + p.z * .35f};
            }
        }
    }
}

float SceneEffects::Solver::error() const {
    float error = 0;
    for (const auto& link : links)
        error = std::max(error, std::abs(length(points[link.b] - points[link.a]) - link.length));
    return error;
}

void SceneEffects::face(const studio::Json& weights) {
    auto weight = [&](const char* name) {
        const auto value = weights.value(name, 0.f);
        if (!std::isfinite(value) || value < 0 || value > 1) throw std::runtime_error("face weight outside [0,1]");
        return value;
    };
    const auto smile = weight("smile"), blink = weight("blink"), jaw = weight("jaw");
    smile_ = smile; blink_ = blink; jaw_ = jaw;
}

void SceneEffects::place(Vec origin, const Ground& ground) {
    fabric_ = {};
    cloth_ = {};
    water_ = {};
    const Vec anchor = origin + Vec{1.55f, 2.25f, .45f};
    for (int y = 0; y < clothHeight; ++y)
        for (int x = 0; x < clothWidth; ++x)
            fabric_.points.push_back(anchor + Vec{(x - 4) * .18f, -y * .17f, 0});
    fabric_.previous = fabric_.points;
    for (int y = 0; y < clothHeight; ++y) {
        for (int x = 0; x < clothWidth; ++x) {
            const int i = y * clothWidth + x;
            if (x + 1 < clothWidth) fabric_.link(i, i + 1);
            if (x + 2 < clothWidth) fabric_.link(i, i + 2);
            if (y + 1 < clothHeight) fabric_.link(i, i + clothWidth);
            if (y + 2 < clothHeight) fabric_.link(i, i + 2 * clothWidth);
            if (y + 1 < clothHeight && x + 1 < clothWidth) {
                fabric_.link(i, i + clothWidth + 1);
                fabric_.link(i + 1, i + clothWidth);
            }
        }
    }
    faces(cloth_, clothWidth, clothHeight, {227, 137, 42}, {155, 65, 32});
    cloth_.vertices = fabric_.points;

    pond_ = origin + Vec{-2.5f, 0, .35f};
    pond_.y = ground(pond_.x, pond_.z).value_or(origin.y) + .28f;
    const float spacing = 2 * waterRadius / (waterSize - 1);
    for (int z = 0; z < waterSize; ++z)
        for (int x = 0; x < waterSize; ++x)
            water_.vertices.push_back(pond_ + Vec{x * spacing - waterRadius, 0, z * spacing - waterRadius});
    faces(water_, waterSize, waterSize, {45, 105, 130}, {44, 111, 137});
}

std::optional<float> SceneEffects::waterHeight(float x, float z) const {
    if (water_.vertices.empty() || std::abs(x - pond_.x) > waterRadius + .0001f ||
        std::abs(z - pond_.z) > waterRadius + .0001f) return {};
    return pond_.y + .055f * std::sin(4 * time_ + 2 * (x - pond_.x))
        + .032f * std::sin(2.7f * time_ - 3 * (z - pond_.z));
}

void SceneEffects::fall(const studio::Scene& scene, const studio::Skinned& skin, const Transform& root, Vec velocity) {
    if (!ragdoll_.points.empty()) {
        ragdoll_ = {};
        restJoints_.clear();
        restVertices_.clear();
        return;
    }
    const float scale = scene.entities[scene.actor].scale;
    const auto world = [&](Vec local) { return root.position + root.rotation.apply(local * scale); };
    restJoints_.resize(skin.joints.size());
    std::ranges::transform(skin.joints, restJoints_.begin(), world);
    restVertices_.resize(skin.vertices.size());
    std::ranges::transform(skin.vertices, restVertices_.begin(), world);
    ragdoll_.points = restJoints_;
    ragdoll_.previous = restJoints_;
    for (std::size_t i = 0; i < scene.rig.bones.size(); ++i) {
        const auto parent = scene.rig.bones[i].parent;
        if (parent >= 0) {
            ragdoll_.link(parent, static_cast<int>(i));
            const auto grandparent = scene.rig.bones[parent].parent;
            if (grandparent >= 0) ragdoll_.link(grandparent, static_cast<int>(i));
        }
        const auto height = restJoints_[i].y - root.position.y;
        ragdoll_.previous[i] = restJoints_[i] - (velocity + root.rotation.z * (height * 1.6f)) * World::timestep;
    }
}

void SceneEffects::step(float dt, const Ground& ground) {
    time_ += dt;
    ragdoll_.step(dt, 0, [](Vec) { return Vec{0, -9.81f, 0}; }, ground);
    fabric_.step(dt, clothWidth, [&](Vec p) {
        return Vec{0, -5.f, 7.f * std::sin(time_ * 3.1f + p.x * 2)};
    }, ground);
    cloth_.vertices = fabric_.points;
    for (auto& vertex : water_.vertices)
        vertex.y = waterHeight(vertex.x, vertex.z).value_or(pond_.y);
}

std::vector<Vec> SceneEffects::deform(const studio::Scene& scene, const studio::Skinned& skin,
                                      const Transform& root) const {
    auto result = skin.vertices;
    if (!ragdoll_.points.empty()) {
        const float invScale = 1.f / scene.entities[scene.actor].scale;
        for (std::size_t i = 0; i < result.size(); ++i) {
            Vec world{};
            for (const auto influence : scene.rig.weights[i]) {
                const auto joint = influence.joint;
                const auto parent = scene.rig.bones[joint].parent;
                auto offset = restVertices_[i] - restJoints_[joint];
                if (parent >= 0)
                    offset = rotateBetween(offset, restJoints_[joint] - restJoints_[parent],
                                           ragdoll_.points[joint] - ragdoll_.points[parent]);
                world = world + (ragdoll_.points[joint] + offset) * influence.weight;
            }
            result[i] = inverse(root.rotation, world - root.position) * invScale;
        }
        return result;
    }

    if (smile_ == 0 && blink_ == 0 && jaw_ == 0) return result;
    const auto head = std::ranges::find(scene.rig.bones, "head", &studio::Bone::id);
    if (head == scene.rig.bones.end()) return result;
    const auto index = std::distance(scene.rig.bones.begin(), head);
    const auto bind=head->bind;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto vertex = scene.rig.mesh.vertices[i] - bind;
        const float front = std::clamp((vertex.z + .015f) * 14.f, 0.f, 1.f);
        for (const auto influence : scene.rig.weights[i]) {
            if (influence.joint != index) continue;
            const auto weight = front * influence.weight;
            const float mouth = deformation(vertex.y, .035f, .13f);
            const float eye = deformation(vertex.y, .135f, .08f);
            result[i].y += weight * (smile_ * mouth * std::abs(vertex.x) * .7f
                - jaw_ * mouth * .045f - blink_ * eye * .024f);
            result[i].x += weight * smile_ * mouth * vertex.x * .22f;
        }
    }
    return result;
}

studio::Json SceneEffects::inspect() const {
    const auto clothTip = cloth_.vertices.empty() ? Vec{} : cloth_.vertices.back();
    return {{"face", {{"smile", smile_}, {"blink", blink_}, {"jaw", jaw_}}},
            {"ragdoll", {{"active", !ragdoll_.points.empty()}, {"joints", ragdoll_.points.size()},
                         {"root", ragdoll_.points.empty() ? vectorJson({}) : vectorJson(ragdoll_.points.front())},
                         {"constraintError", ragdoll_.error()}}},
            {"cloth", {{"vertices", cloth_.vertices.size()}, {"tip", vectorJson(clothTip)},
                       {"constraintError", fabric_.error()}}},
            {"water", {{"vertices", water_.vertices.size()}, {"centreHeight", waterHeight(pond_.x, pond_.z).value_or(0)}}}};
}

void CpuProfile::sample(Values values) {
    latest_ = values;
    ++frames_;
    for (std::size_t i = 0; i < values.size(); ++i) {
        sum_[i] += values[i];
        peak_[i] = std::max(peak_[i], values[i]);
    }
}

studio::Json CpuProfile::inspect() const {
    studio::Json result = {{"ticks", frames_}};
    constexpr std::array labels{"physics", "streaming", "animation", "effects"};
    for (std::size_t i = 0; i < labels.size(); ++i)
        result[labels[i]] = {{"lastMs", latest_[i]}, {"meanMs", frames_ ? sum_[i] / frames_ : 0},
                            {"peakMs", peak_[i]}};
    return result;
}
}
