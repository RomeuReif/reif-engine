#pragma once

#include "world.hpp"

namespace ri {

Json renderFrame(const World& world,const fs::path& image,const std::string& backend);
#ifdef ENGINE_GPU
void playGpu(World& world);
Json renderGpuFrame(const World& world,const fs::path& image);
#endif
studio::Mesh boxMesh(Vec half,studio::Color color);

} // namespace ri
