#pragma once

#include "multiplayer.hpp"

namespace ri {

Json renderFrame(const World& world,const fs::path& image,const std::string& backend,
                 const std::vector<ReplicaObject>* replicas=nullptr);
#ifdef ENGINE_GPU
void playGpu(World& world,MultiplayerClient* client=nullptr);
Json benchmarkGpu(World& world,int frames,int warmup);
Json renderGpuFrame(const World& world,const fs::path& image,const std::vector<ReplicaObject>* replicas);
#endif
studio::Mesh boxMesh(Vec half,studio::Color color);

} // namespace ri
