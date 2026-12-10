#include "world.hpp"

#include <algorithm>
#include <numbers>

namespace ri {
namespace {
struct Pose {
    std::vector<Vec> points;
    std::vector<Rotation> global,local;
    Vec pelvis{};
};
Vec lerp(Vec a,Vec b,float t) { return a+(b-a)*t; }
Vec inverse(Rotation r,Vec p) { return {dot(r.x,p),dot(r.y,p),dot(r.z,p)}; }

void fk(const studio::Rig& rig,Pose& pose) {
    for(int i=0;i<int(rig.bones.size());++i) {
        const auto& bone=rig.bones[i];
        if(bone.parent<0) {
            pose.points[i]=bone.bind+pose.pelvis;
            pose.global[i]=pose.local[i];
        } else {
            const auto parent=bone.parent;
            pose.points[i]=pose.points[parent]+pose.global[parent].apply(bone.bind-rig.bones[parent].bind);
            pose.global[i]=pose.global[parent].then(pose.local[i]);
        }
    }
}
Rotation alignment(Vec from,Vec to) {
    from=unit(from); to=unit(to);
    const float c=std::clamp(dot(from,to),-1.f,1.f);
    if(c>.99999f) return {};
    Vec axis=unit(cross(from,to));
    if(dot(axis,axis)<.01f) axis=unit(cross(from,std::abs(from.y)<.8f?Vec{0,1,0}:Vec{1,0,0}));
    const float s=std::sqrt(std::max(0.f,1-c*c));
    auto apply=[&](Vec v){return v*c+cross(axis,v)*s+axis*(dot(axis,v)*(1-c));};
    return {apply({1,0,0}),apply({0,1,0}),apply({0,0,1})};
}
void rotateGlobal(const studio::Rig& rig,Pose& pose,int joint,Rotation next) {
    const int parent=rig.bones[joint].parent;
    const auto basis=parent<0?Rotation{}:pose.global[parent];
    pose.local[joint]={inverse(basis,next.x),inverse(basis,next.y),inverse(basis,next.z)};
    fk(rig,pose);
}
void solve(const studio::Rig& rig,Pose& pose,const std::array<int,3>& chain,Vec goal,Vec pole) {
    const auto [a,b,c]=chain;
    const Vec origin=pose.points[a];
    const float left=std::sqrt(dot(pose.points[b]-origin,pose.points[b]-origin));
    const float right=std::sqrt(dot(pose.points[c]-pose.points[b],pose.points[c]-pose.points[b]));
    if(std::min(left,right)<1e-5f) return;
    const Vec diff=goal-origin;
    const float distance=std::clamp(std::sqrt(dot(diff,diff)),std::abs(left-right)+.0002f,left+right-.0002f);
    const auto direction=unit(diff);
    if(dot(direction,direction)<.1f) return;
    auto bend=unit(pole-direction*dot(direction,pole));
    if(dot(bend,bend)<.1f) bend=unit(cross(direction,Vec{0,1,0}));
    if(dot(bend,bend)<.1f) bend={1,0,0};
    const auto along=(left*left-right*right+distance*distance)/(2*distance);
    const auto knee=origin+direction*along+bend*std::sqrt(std::max(0.f,left*left-along*along));
    rotateGlobal(rig,pose,a,alignment(pose.points[b]-origin,knee-origin).then(pose.global[a]));
    rotateGlobal(rig,pose,b,alignment(pose.points[c]-pose.points[b],origin+direction*distance-pose.points[b]).then(pose.global[b]));
}
}

void Animator::step(const studio::Scene& scene,const Transform& root,float speed,float dt,
                    const std::function<std::optional<float>(float,float)>& ground) {
    ++samples_;
    filteredSpeed_=std::lerp(filteredSpeed_,speed,std::min(1.f,dt*9));
    const std::string next=filteredSpeed_<graph_.idleThreshold?"idle":filteredSpeed_<graph_.runThreshold?"walk":"run";
    if(next!=state_) { state_=next; ++transitions_; }
    const float move=std::clamp(filteredSpeed_/graph_.walkBlendEnd,0.f,1.f);
    const float run=std::clamp((filteredSpeed_-graph_.runBlendStart)/(graph_.runBlendEnd-graph_.runBlendStart),0.f,1.f);
    weights_={1-move,move*(1-run),move*run};
    phase_=std::fmod(phase_+dt*filteredSpeed_*(2.05f-run*.38f),2*std::numbers::pi_v<float>);
    reachWeight_=std::lerp(reachWeight_,reaching_?1.f:0.f,std::min(1.f,dt*8));

    const auto& rig=scene.rig;
    const auto n=rig.bones.size();
    Pose pose{std::vector<Vec>(n),std::vector<Rotation>(n),std::vector<Rotation>(n)};
    auto index=[&](const std::string& id) {
        const auto it=std::ranges::find(rig.bones,id,&studio::Bone::id);
        return it==rig.bones.end()?-1:int(it-rig.bones.begin());
    };
    for(int i=0;i<int(n);++i) {
        const auto& id=rig.bones[i].id;
        const float sign=id.ends_with(".R")?-1.f:1.f;
        const float wave=std::sin(phase_)*sign;
        Vec angles=scene.pose[i];
        if(id.starts_with("thigh.")) angles.x+=wave*(weights_[1]*26+weights_[2]*40);
        if(id.starts_with("shin.")) angles.x+=std::max(0.f,-wave)*(weights_[1]*35+weights_[2]*53);
        if(id.starts_with("upper_arm.")) angles.x-=wave*(weights_[1]*17+weights_[2]*29)*(1-reachWeight_);
        if(id.starts_with("forearm.")) angles.x-=weights_[1]*15+weights_[2]*48;
        if(id=="chest") { angles.x+=weights_[2]*13; angles.y+=std::sin(phase_)*move*8*(1-reachWeight_); }
        pose.local[i]=studio::euler(angles);
    }
    fk(rig,pose);

    const float scale=scene.entities[scene.actor].scale;
    const auto world=[&](Vec p){return root.position+root.rotation.apply(p*scale);};
    struct Support {
        std::array<int,3> chain;
        std::optional<Vec> goal;
        float clearance{};
        bool planted{};
    };
    std::array<Support,2> support{};
    float pelvisDrop=0;
    for(int side=0;side<2;++side) {
        const std::string s=side==0?".L":".R";
        auto& foot=support[side];
        auto& leg=foot.chain;
        leg={index("thigh"+s),index("shin"+s),index("foot"+s)};
        if(std::ranges::min(leg)<0) continue;
        const float wave=std::sin(phase_)*(side==0?1.f:-1.f);
        foot.planted=move<.18f || wave>=0;
        const auto hip=world(pose.points[leg[0]]);
        auto point=world(pose.points[leg[2]]);
        if(foot.planted && planted_[side] && anchors_[side]) {
            const auto offset=*anchors_[side]-hip;
            if(std::hypot(offset.x,offset.z)<.33f*scale) point=*anchors_[side];
        }
        const float horizontal=std::hypot(point.x-hip.x,point.z-hip.z);
        const float maxStride=std::lerp(.19f,.35f,run)*scale;
        if(horizontal>maxStride) {
            const float fit=maxStride/horizontal;
            point.x=std::lerp(hip.x,point.x,fit);
            point.z=std::lerp(hip.z,point.z,fit);
        }
        const auto height=ground(point.x,point.z);
        if(!height) continue;
        foot.clearance=rig.bones[leg[2]].bind.y*scale-.025f;
        point.y=*height+foot.clearance+(foot.planted?0.f:-wave*move*.19f);
        foot.goal=point;
        if(foot.planted) {
            const auto a=rig.bones[leg[1]].bind-rig.bones[leg[0]].bind;
            const auto b=rig.bones[leg[2]].bind-rig.bones[leg[1]].bind;
            const float length=(std::sqrt(dot(a,a))+std::sqrt(dot(b,b)))*scale-.012f;
            const float depth=std::hypot(hip.x-point.x,hip.z-point.z);
            const float allowable=std::sqrt(std::max(0.f,length*length-depth*depth));
            pelvisDrop=std::max(pelvisDrop,hip.y-point.y-allowable);
        }
    }
    // O ajuste visual do quadril dá alcance à perna sem mover a cápsula física.
    pose.pelvis={0,-std::min(.36f,pelvisDrop)/scale,0};
    fk(rig,pose);
    for(int side=0;side<2;++side) {
        const std::string s=side==0?".L":".R";
        const std::array arm{index("upper_arm"+s),index("forearm"+s),index("hand"+s)};
        if(reachWeight_>.003f && std::ranges::min(arm)>=0) {
            const float sign=side==0?1.f:-1.f;
            const auto target=lerp(pose.points[arm[2]],graph_.handTargets[side]+pose.pelvis,reachWeight_);
            solve(rig,pose,arm,target,{sign,0,-.15f});
            const auto residual=pose.points[arm[2]]-target;
            handError_[side]=std::sqrt(dot(residual,residual))*scale;
            ++handsSamples_;
            maxHand_=std::max(maxHand_,handError_[side]);
        } else handError_[side]=0;

        const auto& foot=support[side];
        const auto& leg=foot.chain;
        if(!foot.goal) {
            anchors_[side].reset();
            planted_[side]=false;
            footError_[side]=0;
            continue;
        }
        const auto goal=inverse(root.rotation,*foot.goal-root.position)*(1/scale);
        solve(rig,pose,leg,goal,{0,0,1});
        const auto actual=world(pose.points[leg[2]]);
        const auto actualGround=ground(actual.x,actual.z).value_or(foot.goal->y-foot.clearance);
        const auto front=world(pose.points[leg[2]]+Vec{0,0,.16f});
        const auto back=world(pose.points[leg[2]]-Vec{0,0,.16f});
        const auto pitch=std::atan2(ground(front.x,front.z).value_or(actualGround)-
                                     ground(back.x,back.z).value_or(actualGround),.32f*scale);
        rotateGlobal(rig,pose,leg[2],studio::euler({-pitch*57.2957795f,0,0}));
        footError_[side]=std::abs(actual.y-foot.clearance-actualGround);
        anchors_[side]=foot.planted?foot.goal:std::nullopt;
        planted_[side]=foot.planted;
        if(foot.planted && samples_>30) { ++feetSamples_; maxFoot_=std::max(maxFoot_,footError_[side]); }
    }

    skin_.joints=pose.points;
    skin_.vertices.clear();
    skin_.vertices.reserve(rig.mesh.vertices.size());
    for(std::size_t i=0;i<rig.mesh.vertices.size();++i) {
        Vec position{};
        for(const auto& influence:rig.weights[i]) {
            const int j=influence.joint;
            position=position+(pose.points[j]+pose.global[j].apply(rig.mesh.vertices[i]-rig.bones[j].bind))*influence.weight;
        }
        skin_.vertices.push_back(position);
    }
}
studio::Json Animator::inspect() const {
    return {{"state",state_},{"blend",weights_},{"transitions",transitions_},{"handLayer",reachWeight_},
            {"footError",footError_},{"planted",planted_},{"footSamples",feetSamples_},{"maxFootError",maxFoot_},
            {"handError",handError_},{"handSamples",handsSamples_},{"maxHandError",maxHand_}};
}
}
