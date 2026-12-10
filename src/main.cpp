#include "runtime.hpp"

#ifdef ENGINE_WITH_VIDEO
#include "video.hpp"
#include <SDL3/SDL_main.h>
#endif

#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {

using nlohmann::json;

void emit(const json& payload) {
    std::cout << payload.dump(2) << '\n';
}

void help() {
    std::cerr << "engine capabilities\n"
              << "engine inspect|validate|play <scene.json>\n"
              << "engine replay <scene.json> <replay.json> [--frame image.bmp]\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        help();
        return 2;
    }

    const std::string_view command = argv[1];
    std::string_view phase = "arguments";
    try {
        if (command == "capabilities" && argc == 2) {
#ifdef ENGINE_WITH_VIDEO
            constexpr bool video = true;
#else
            constexpr bool video = false;
#endif
            emit({{"protocolVersion", 1}, {"sceneSchemaVersion", 1},
                  {"ticksPerSecond", engine::ticksPerSecond}, {"video", video},
                  {"commands", video ? json::array({"capabilities", "inspect", "validate", "replay", "play"})
                                     : json::array({"capabilities", "inspect", "validate", "replay"})}});
            return 0;
        }

        const bool replayCommand = command == "replay";
        const bool hasFrame = replayCommand && argc == 6 && std::string_view(argv[4]) == "--frame";
        const bool sceneCommand = command == "inspect" || command == "validate" || command == "play";
        if (!(replayCommand && (argc == 4 || hasFrame)) && !(sceneCommand && argc == 3)) {
            help();
            emit({{"ok", false}, {"code", "INVALID_ARGUMENTS"}});
            return 2;
        }

        phase = "scene";
        auto scene = engine::loadScene(argv[2]);
        if (command == "inspect") {
            emit(engine::describe(scene));
            return 0;
        }
        if (command == "validate") {
            emit({{"ok", true}, {"scene", scene.id}});
            return 0;
        }

        engine::World world(std::move(scene));
        phase = "video";
        if (command == "play") {
#ifdef ENGINE_WITH_VIDEO
            emit({{"ok", true}, {"reachedExit", engine::play(world)},
                  {"state", engine::describe(world.snapshot())}});
            return 0;
#else
            throw std::runtime_error("binary was built with ENGINE_VIDEO=OFF");
#endif
        }

        phase = "replay";
        const auto replay = engine::loadReplay(argv[3]);
        for (const auto& step : replay.steps) {
            for (int tick = 0; tick < step.ticks; ++tick) world.step(step.actions);
        }

        const bool passed = world.snapshot() == replay.expected;
        json result = {{"ok", passed}, {"actual", engine::describe(world.snapshot())},
                       {"expected", engine::describe(replay.expected)}};
        if (!passed) result["code"] = "REPLAY_MISMATCH";
        if (hasFrame) {
            phase = "video";
#ifdef ENGINE_WITH_VIDEO
            engine::renderSnapshot(world, argv[5]);
            result["frame"] = argv[5];
#else
            throw std::runtime_error("binary was built with ENGINE_VIDEO=OFF");
#endif
        }
        emit(result);
        return passed ? 0 : 1;
    } catch (const std::exception& error) {
        json diagnostic{{"ok", false}, {"code", "ENGINE_ERROR"}, {"phase", phase},
                        {"message", error.what()}};
        if (phase == "scene") diagnostic["file"] = argv[2];
        if (phase == "replay") diagnostic["file"] = argv[3];
        emit(diagnostic);
        return 2;
    }
}
