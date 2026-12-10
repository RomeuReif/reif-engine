#include "survival.hpp"

#ifdef ENGINE_WITH_VIDEO
#include <SDL3/SDL_main.h>
#endif

#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using survival::Json;

void emit(const Json& data) {
    std::cout << data.dump(2) << '\n';
}

void requireVideo() {
#ifndef ENGINE_WITH_VIDEO
    throw std::runtime_error("binary built without video support");
#endif
}
}

int main(int argc, char* argv[]) {
    using namespace survival;
    const std::string_view command = argc > 1 ? argv[1] : "";
    try {
        if (command == "capabilities" && argc == 2) {
            std::vector<std::string> commands{"capabilities", "inspect <scene>", "validate <scene>",
                "preview <scene> <patch>", "apply <scene> <patch>", "replay <scene> <replay>"};
#ifdef ENGINE_WITH_VIDEO
            commands.insert(commands.end(), {"play <scene>", "frame <scene> <bmp>",
                "replay <scene> <replay> --frame <bmp>", "record <scene> <replay> <folder>"});
#endif
            emit({{"protocolVersion", 1}, {"tickRate", engine::ticksPerSecond},
                  {"commands", commands}, {"patchOperations", {"setRule"}},
                  {"replay", "fixed-tick"}});
            return 0;
        }
        if ((command == "preview" || command == "apply") && argc == 4) {
            const auto result = editRule(argv[2], argv[3], command == "apply");
            emit(result);
            return result.at("ok").get<bool>() ? 0 : 3;
        }
        if (argc >= 3 && (command == "inspect" || command == "validate" || command == "replay" ||
                          command == "play" || command == "frame" || command == "record")) {
            auto doc = loadDocument(argv[2]);
            if (command == "inspect" && argc == 3) { emit(inspect(doc)); return 0; }
            if (command == "validate" && argc == 3) {
                emit({{"ok", true}, {"revision", doc.revision}});
                return 0;
            }
            Session session(std::move(doc.scenario));
            if (command == "frame" && argc == 4) {
                requireVideo();
#ifdef ENGINE_WITH_VIDEO
                capture(session, argv[3]);
                emit({{"ok", true}, {"frame", argv[3]}, {"state", session.snapshot()}});
                return 0;
#endif
            }
            if (command == "play" && argc == 3) {
                requireVideo();
#ifdef ENGINE_WITH_VIDEO
                play(session);
                emit({{"ok", true}, {"state", session.snapshot()}, {"events", session.events()}});
                return 0;
#endif
            }
            if (command == "record" && argc == 5) {
                requireVideo();
#ifdef ENGINE_WITH_VIDEO
                const auto replay = loadReplay(argv[3]);
                const fs::path folder = argv[4];
                fs::create_directories(folder);
                if (!fs::is_empty(folder)) throw std::runtime_error("recording folder must be empty");
                int frame = 0;
                auto result = runReplay(session, replay, [&](const Session& sample) {
                    const int tick = sample.snapshot().at("tick").get<int>();
                    if (tick % 3 != 0 && !sample.won() && !sample.lost()) return;
                    std::ostringstream name;
                    name << "frame-" << std::setfill('0') << std::setw(5) << frame++ << ".bmp";
                    capture(sample, folder / name.str());
                });
                result.update({{"frames", frame}, {"framesPerSecond", 20},
                               {"revision", doc.revision}});
                emit(result);
                return result.at("ok").get<bool>() ? 0 : 1;
#endif
            }
            const bool captureReplay = argc == 6 && std::string_view(argv[4]) == "--frame";
            if (command == "replay" && (argc == 4 || captureReplay)) {
                auto result = runReplay(session, loadReplay(argv[3]));
                result["revision"] = doc.revision;
                if (captureReplay) {
                    requireVideo();
#ifdef ENGINE_WITH_VIDEO
                    capture(session, argv[5]);
                    result["frame"] = argv[5];
#endif
                }
                emit(result);
                return result.at("ok").get<bool>() ? 0 : 1;
            }
        }
        emit({{"ok", false}, {"code", "INVALID_ARGUMENTS"},
              {"message", "run survival capabilities for command syntax"}});
        return 2;
    } catch (const std::exception& error) {
        emit({{"ok", false}, {"code", "INVALID_OR_UNAVAILABLE"},
              {"command", command}, {"message", error.what()}});
        return 2;
    }
}
