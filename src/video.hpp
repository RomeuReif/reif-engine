#pragma once

#include "runtime.hpp"

#include <filesystem>

namespace engine {

bool play(World& world);
void renderSnapshot(const World& world, const std::filesystem::path& image);

} // namespace engine
