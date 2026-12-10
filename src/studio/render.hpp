#pragma once
#include "studio.hpp"
#include <SDL3/SDL.h>
#include <cstdint>

namespace studio {
inline constexpr int windowWidth=1280, windowHeight=760, viewWidth=970, viewHeight=621;
inline constexpr int viewX=14, viewY=81;
struct Camera {
    Vec position, right, up, forward;
    float focal;
    bool insideView=false;
    explicit Camera(const Scene& scene,const ViewState& view);
    Vec relative(Vec p) const;
    Vec project(Vec p) const;
    Vec ray(float x,float y) const;
};
struct Gizmo { Vec start; std::array<Vec,3> tips; float size; };
Gizmo projectGizmo(const Camera& camera, Vec origin);
inline constexpr std::array<Vec,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
std::vector<Vec> previewPose(const Scene& scene,const ViewState& view);

class Viewport {
public:
    explicit Viewport(SDL_Renderer* renderer);
    ~Viewport();
    Viewport(const Viewport&)=delete;
    Viewport& operator=(const Viewport&)=delete;
    void draw(const Document& doc,const ViewState& view);
    bool visible(Vec projected) const;
    int entityAt(float x,float y) const;
private:
    struct Point { Vec p; Vec light; float weight; };
    static constexpr int shadowSize=512;
    void raster(const Point& a,const Point& b,const Point& c,Color color,bool heat,int owner);
    void triangle(const Camera& camera,Vec a,Vec b,Vec c,Color color,
                  const std::array<float,3>& weight={},bool heat=false,int owner=-1);
    void castShadow(Vec a,Vec b,Vec c);
    Vec lightPoint(Vec world) const;
    std::vector<std::uint32_t> pixels_;
    std::vector<float> depth_, shadowDepth_;
    std::vector<int> owners_;
    Vec shadowCenter_{};
    struct Lamp { Vec position; float radius, power; Color color; };
    std::vector<Lamp> lights_;
    SDL_Renderer* renderer_;
    SDL_Texture* texture_;
};
}
