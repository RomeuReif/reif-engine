#include "environment.hpp"

#include <algorithm>

namespace ri {
void Atmosphere::advance(float dt) {
    if(hoursPerSecond==0) return;
    hour=std::fmod(hour+dt*hoursPerSecond,24.f);
    const float angle=(hour-6.f)*std::numbers::pi_v<float>/12.f;
    const float solar=std::sin(angle);
    const float daylight=std::clamp(solar*2.5f+.2f,0.f,1.f);
    const float twilight=std::clamp(1.f-std::abs(solar)*3.3f,0.f,1.f)*.75f;
    light=studio::unit({-std::cos(angle)*.8f,std::max(solar,.1f),.27f});
    color=Vec{3.7f,3.1f,2.6f}*daylight+Vec{1.45f,.47f,.24f}*twilight;
    sky=Vec{.055f,.074f,.14f}*(1-daylight)+Vec{.50f,.66f,.75f}*daylight+
        Vec{.23f,.073f,.019f}*twilight;
    ambient=.19f+.81f*daylight;
}

float Dust::random() {
    seed_=seed_*1664525u+1013904223u;
    return float(seed_>>8)/16777216.f;
}
void Dust::emit(Vec origin,int count) {
    for(int i=0;i<count && particles_.size()<96;++i) {
        const float life=.38f+random()*.92f;
        particles_.push_back({origin+Vec{(random()-.5f)*.20f,.03f,(random()-.5f)*.20f},
            {(random()-.5f)*1.7f,.4f+random(),(random()-.5f)*1.7f},life,life,.07f+random()*.08f});
        ++emitted_;
    }
}
void Dust::tick(float dt) {
    for(auto& particle:particles_) {
        particle.remaining-=dt;
        particle.position=particle.position+particle.velocity*dt;
        particle.velocity.y+=.30f*dt;
        particle.size+=dt*.12f;
    }
    std::erase_if(particles_,[](const Particle& p){return p.remaining<=0;});
}
}
