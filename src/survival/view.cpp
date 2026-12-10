#include "survival.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <functional>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace survival {
namespace {

constexpr int width = 800, height = 450;
constexpr double focal = 480.;
constexpr double eyeHeight = 23.;
constexpr double wallHeight = 51.;
constexpr double infinity = std::numeric_limits<double>::infinity();

using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;
using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;

void require(bool success) {
    if (!success) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
}

struct Vec {
    double x, y;
};

struct Color {
    Uint8 r, g, b;
};

void color(SDL_Renderer* renderer, Color value) {
    SDL_SetRenderDrawColor(renderer, value.r, value.g, value.b, 255);
}

void box(SDL_Renderer* renderer, float x, float y, float w, float h, Color tint) {
    color(renderer, tint);
    const SDL_FRect shape{x, y, w, h};
    SDL_RenderFillRect(renderer, &shape);
}

double hit(Vec origin, Vec ray, const Rect& rect) {
    double near = 0.1, far = infinity;
    auto axis = [&](double pos, double delta, int min, int extent) {
        if (std::abs(delta) < 1e-9) return pos >= min && pos <= min + extent;
        auto first = (min-pos) / delta;
        auto second = (min+extent-pos) / delta;
        if (first > second) std::swap(first, second);
        near = std::max(near, first);
        far = std::min(far, second);
        return near <= far;
    };
    if (!axis(origin.x, ray.x, rect.x, rect.width) ||
        !axis(origin.y, ray.y, rect.y, rect.height)) return infinity;
    return near;
}

Color shade(Color tint, double depth, double variation = 1.) {
    const auto factor = std::clamp((1.15 - depth/1100.) * variation, 0.35, 1.);
    return {Uint8(tint.r*factor), Uint8(tint.g*factor), Uint8(tint.b*factor)};
}

struct Wall {
    Rect bounds;
    Color color;
};

struct Sprite {
    double depth, center, width, height;
    Color tint;
    bool humanoid;
};

Color itemColor(Item item) {
    switch (item) {
        case Item::supply: return {247, 168, 79};
        case Item::water: return {87, 204, 230};
        case Item::food: return {182, 220, 107};
        case Item::bandage: return {231, 232, 226};
    }
    return {255, 255, 255};
}

void renderScene(SDL_Renderer* renderer, const Session& session) {
    const auto& player = session.player();
    const auto& scene = session.world().scene();
    const Vec origin{player.x + player.width*.5, player.y + player.height*.5};
    const double angle = session.heading() * std::numbers::pi / 180.;
    const Vec front{std::cos(angle), std::sin(angle)};
    const Vec right{-front.y, front.x};

    box(renderer, 0, 0, width, height/2, {92, 127, 141});
    box(renderer, 0, 175, width, 50, {116, 147, 151});
    box(renderer, 0, height/2, width, height/2, {63, 71, 52});
    for (int y = height/2+1; y < height; ++y) {
        const double distance = focal * eyeHeight / (y-height/2.);
        if (static_cast<int>(distance/22.) % 2 == 0) {
            color(renderer, shade({78, 84, 60}, distance, 0.94));
            SDL_RenderLine(renderer, 0, float(y), width, float(y));
        }
    }

    std::vector<Wall> walls{
        {{-1,-1,scene.width+2,1},{80,101,88}}, {{-1,scene.height,scene.width+2,1},{80,101,88}},
        {{-1,0,1,scene.height},{80,101,88}}, {{scene.width,0,1,scene.height},{80,101,88}}
    };
    for (const auto& entity : scene.entities) {
        if (entity.role == engine::Role::solid) walls.push_back({entity.bounds, {140, 142, 112}});
    }

    // Cada coluna guarda a profundidade da parede para ocultar objetos atrás dela.
    std::array<double, width> depth{};
    for (int x = 0; x < width; ++x) {
        const double slope = (x + .5 - width/2.)/focal;
        const Vec ray{front.x + right.x*slope, front.y + right.y*slope};
        const Wall* nearest = nullptr;
        depth[x] = infinity;
        for (const auto& wall : walls) {
            const double distance = hit(origin, ray, wall.bounds);
            if (distance < depth[x]) { depth[x] = distance; nearest = &wall; }
        }
        if (!nearest) continue;
        const auto top = std::clamp(height/2. - focal*(wallHeight-eyeHeight)/depth[x], 0., double(height));
        const auto bottom = std::clamp(height/2. + focal*eyeHeight/depth[x], 0., double(height));
        const auto texture = static_cast<int>((origin.x + ray.x*depth[x] +
                                               origin.y + ray.y*depth[x])/6);
        color(renderer, shade(nearest->color, depth[x], texture%2 == 0 ? 1. : .92));
        SDL_RenderLine(renderer, float(x), float(top), float(x), float(bottom));
    }

    std::vector<Sprite> sprites;
    auto add = [&](const Rect& rect, double w, double h, Color tint, bool humanoid = false) {
        const Vec delta{rect.x + rect.width*.5-origin.x, rect.y + rect.height*.5-origin.y};
        const double distance = front.x*delta.x + front.y*delta.y;
        if (distance < 2.) return;
        const double lateral = right.x*delta.x + right.y*delta.y;
        sprites.push_back({distance, width/2. + lateral*focal/distance, w, h, tint, humanoid});
    };
    for (const auto& entity : scene.entities) {
        if (entity.role == engine::Role::exit) add(entity.bounds, 20, 42, {113, 235, 177});
    }
    for (const auto& pickup : session.scenario().pickups) {
        if (!pickup.collected) add(pickup.bounds, 10, 9, itemColor(pickup.item));
    }
    for (const auto& threat : session.scenario().threats) {
        add(threat.bounds, 14, 37, {191, 116, 103}, true);
    }
    std::ranges::sort(sprites, std::greater<>{}, &Sprite::depth);
    for (const auto& sprite : sprites) {
        const double scale = std::min(8., focal/sprite.depth);
        const double half = sprite.width*scale*.5;
        const double bottom = height/2. + eyeHeight*scale;
        for (int x = std::max(0, int(sprite.center-half));
             x < std::min(width, int(sprite.center+half+1)); ++x) {
            if (sprite.depth >= depth[x]) continue;
            const bool head = std::abs(x-sprite.center) <= half*.45;
            const auto fullHeight = sprite.humanoid && !head ? sprite.height*.72 : sprite.height;
            const auto top = std::max(0., bottom-fullHeight*scale);
            color(renderer, shade(sprite.tint, sprite.depth));
            SDL_RenderLine(renderer, float(x), float(top), float(x), float(std::min(bottom, double(height))));
        }
    }

    const auto state = session.snapshot();
    box(renderer, 16, 15, 321, 89, {23, 32, 32});
    color(renderer, {223, 232, 218});
    SDL_RenderDebugText(renderer, 25, 23, "LINHA DO VALE  /  SOBREVIVENCIA");
    const std::array<const char*, 3> labels{"VIDA", "FOME", "SEDE"};
    const std::array<const char*, 3> keys{"health", "hunger", "thirst"};
    const std::array<Color, 3> gauges{{{214,109,93},{217,177,104},{100,173,204}}};
    for (int row = 0; row < 3; ++row) {
        const float y = 40.f + 13.f*row;
        color(renderer, {223, 232, 218});
        SDL_RenderDebugText(renderer, 25, y, labels[row]);
        box(renderer, 76, y+1, 143, 5, {51, 68, 65});
        box(renderer, 76, y+1, 143.f*state.at(keys[row]).get<int>()/100.f, 5, gauges[row]);
    }
    const std::string stock = "CAIXAS " + std::to_string(session.supply()) + "/" +
        std::to_string(session.extractionCost()) + "  AGUA " + state.at("water").dump() +
        "  COMIDA " + state.at("food").dump() + "  CURA " + state.at("bandage").dump();
    color(renderer, {230, 230, 220});
    SDL_RenderDebugText(renderer, 25, 84, stock.c_str());
    SDL_RenderLine(renderer, width/2-4, height/2, width/2+4, height/2);
    SDL_RenderLine(renderer, width/2, height/2-4, width/2, height/2+4);
    box(renderer, 16, height-41, 765, 25, {23, 32, 32});
    color(renderer, {230, 230, 220});
    const char* status = "WASD  MOVER   MOUSE/SETAS  GIRAR   E  INTERAGIR   1  CURA   2  BEBER   3  COMER";
    if (session.won()) status = "EXTRACAO CONCLUIDA   |   ESC  SAIR";
    else if (session.lost()) status = "VOCE NAO SOBREVIVEU   |   ESC  SAIR";
    else if (!session.events().empty()) {
        const auto& last = session.events().back();
        if (state.at("tick").get<int>() - last.at("tick").get<int>() < 130) {
            if (last.at("type") == "extraction_denied") status = "A EXTRACAO EXIGE MAIS SUPRIMENTOS. PROCURE OUTRA CAIXA.";
            else if (last.at("type") == "loot_collected") status = "ITEM COLETADO   |   AS CAIXAS SAO ENTREGUES NO RADIO VERDE";
            else if (last.at("type") == "infected_contact") status = "INFECTADO PROXIMO   |   AFASTE-SE E USE CURA SE DISPONIVEL";
        }
    }
    SDL_RenderDebugText(renderer, 24, height-32, status);
}

} // namespace

void capture(const Session& session, const fs::path& path) {
    const Surface surface(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    require(bool(surface));
    const Renderer renderer(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    require(bool(renderer));
    renderScene(renderer.get(), session);
    require(SDL_RenderPresent(renderer.get()));
    require(SDL_SaveBMP(surface.get(), path.string().c_str()));
}

void play(Session& session) {
    require(SDL_Init(SDL_INIT_VIDEO));
    struct Quit { ~Quit() { SDL_Quit(); } } quit;
    SDL_Window* rawWindow = nullptr;
    SDL_Renderer* rawRenderer = nullptr;
    require(SDL_CreateWindowAndRenderer("Linha do Vale", width, height, SDL_WINDOW_RESIZABLE,
                                        &rawWindow, &rawRenderer));
    const Window window(rawWindow, SDL_DestroyWindow);
    const Renderer renderer(rawRenderer, SDL_DestroyRenderer);
    require(SDL_SetRenderLogicalPresentation(renderer.get(), width, height,
                                              SDL_LOGICAL_PRESENTATION_LETTERBOX));
    SDL_SetWindowRelativeMouseMode(window.get(), true);
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    constexpr auto step = 1. / engine::ticksPerSecond;
    double accumulator = 0.;
    Input pending;
    float turn = 0.f;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_KEY_DOWN &&
                                               event.key.scancode == SDL_SCANCODE_ESCAPE)) return;
            if (event.type == SDL_EVENT_MOUSE_MOTION) {
                turn = std::clamp(turn + event.motion.xrel*.25f, -90.f, 90.f);
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                pending.interact |= event.key.scancode == SDL_SCANCODE_E;
                pending.useBandage |= event.key.scancode == SDL_SCANCODE_1;
                pending.drink |= event.key.scancode == SDL_SCANCODE_2;
                pending.eat |= event.key.scancode == SDL_SCANCODE_3;
            }
        }
        const auto now = Clock::now();
        accumulator += std::min(std::chrono::duration<double>(now-previous).count(), .12);
        previous = now;
        const auto* key = SDL_GetKeyboardState(nullptr);
        while (accumulator >= step) {
            pending.forward = int(key[SDL_SCANCODE_W] || key[SDL_SCANCODE_UP]) -
                              int(key[SDL_SCANCODE_S] || key[SDL_SCANCODE_DOWN]);
            pending.sideways = int(key[SDL_SCANCODE_D]) - int(key[SDL_SCANCODE_A]);
            pending.turn = int(turn) + 3*(int(key[SDL_SCANCODE_RIGHT])-int(key[SDL_SCANCODE_LEFT]));
            turn -= int(turn);
            session.step(pending);
            pending = {};
            accumulator -= step;
        }
        renderScene(renderer.get(), session);
        require(SDL_RenderPresent(renderer.get()));
        SDL_Delay(4);
    }
}

} // namespace survival
