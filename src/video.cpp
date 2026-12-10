#include "video.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>

namespace engine {
namespace {

void require(bool success) {
    if (!success) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
}

using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

struct VideoSession {
    VideoSession() { require(SDL_Init(SDL_INIT_VIDEO)); }
    ~VideoSession() { SDL_Quit(); }
};

void color(SDL_Renderer* renderer, Uint8 red, Uint8 green, Uint8 blue) {
    require(SDL_SetRenderDrawColor(renderer, red, green, blue, 255));
}

void draw(SDL_Renderer* renderer, const World& world) {
    color(renderer, 22, 31, 49);
    require(SDL_RenderClear(renderer));

    color(renderer, 32, 43, 64);
    for (int x = 0; x < world.scene().width; x += 32) {
        require(SDL_RenderLine(renderer, float(x), 0, float(x), float(world.scene().height)));
    }
    for (int y = 0; y < world.scene().height; y += 32) {
        require(SDL_RenderLine(renderer, 0, float(y), float(world.scene().width), float(y)));
    }

    // Desenha o ponto de saída e as paredes antes do jogador para mantê-lo visível.
    for (const auto role : {Role::exit, Role::solid, Role::player}) {
        for (const auto& entity : world.scene().entities) {
            if (entity.role != role) continue;
            switch (role) {
                case Role::exit: color(renderer, 76, 178, 124); break;
                case Role::solid: color(renderer, 112, 132, 169); break;
                case Role::player: color(renderer, 250, 192, 85); break;
            }
            const auto& bounds = entity.bounds;
            const SDL_FRect rect{float(bounds.x), float(bounds.y),
                                 float(bounds.width), float(bounds.height)};
            require(SDL_RenderFillRect(renderer, &rect));
        }
    }
}

} // namespace

bool play(World& world) {
    using Clock = std::chrono::steady_clock;
    VideoSession session;
    SDL_Window* rawWindow = nullptr;
    SDL_Renderer* rawRenderer = nullptr;
    require(SDL_CreateWindowAndRenderer("Engine M0 | WASD / setas | Esc",
        world.scene().width, world.scene().height, 0, &rawWindow, &rawRenderer));
    const Window window(rawWindow, SDL_DestroyWindow);
    const Renderer renderer(rawRenderer, SDL_DestroyRenderer);

    constexpr double stepSeconds = 1.0 / ticksPerSecond;
    auto previous = Clock::now();
    double accumulated = 0;
    bool finished = false;
    while (!finished) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)) {
                return world.snapshot().reachedExit;
            }
        }

        const auto now = Clock::now();
        accumulated += std::min(std::chrono::duration<double>(now - previous).count(), 0.1);
        previous = now;
        const bool* key = SDL_GetKeyboardState(nullptr);
        const Actions actions{key[SDL_SCANCODE_A] || key[SDL_SCANCODE_LEFT],
                              key[SDL_SCANCODE_D] || key[SDL_SCANCODE_RIGHT],
                              key[SDL_SCANCODE_W] || key[SDL_SCANCODE_UP],
                              key[SDL_SCANCODE_S] || key[SDL_SCANCODE_DOWN]};
        while (accumulated >= stepSeconds && !world.snapshot().reachedExit) {
            world.step(actions);
            accumulated -= stepSeconds;
        }
        finished = world.snapshot().reachedExit;
        draw(renderer.get(), world);
        require(SDL_RenderPresent(renderer.get()));
        SDL_Delay(1);
    }
    return true;
}

void renderSnapshot(const World& world, const std::filesystem::path& image) {
    // A superfície SDL permite testar o mesmo desenho mesmo sem monitor.
    const Surface surface(SDL_CreateSurface(world.scene().width, world.scene().height,
                                             SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    require(bool(surface));
    const Renderer renderer(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    require(bool(renderer));
    draw(renderer.get(), world);
    require(SDL_RenderPresent(renderer.get()));
    require(SDL_SaveBMP(surface.get(), image.string().c_str()));
}

} // namespace engine
