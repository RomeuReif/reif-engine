#include "transport.hpp"
#include "level.hpp"
#include "survival_loop.hpp"
#include "quest.hpp"
#include "studio_gameplay.hpp"
#include <chrono>
#include <cmath>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <optional>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace fs=std::filesystem;
using reif::net::Json;
using reif::net::Socket;
using reif::net::Level;
using reif::net::SurvivalLoop;
using reif::net::coordinates;
using reif::net::parsePort;
using studio::Vec;
namespace {
volatile std::sig_atomic_t stopping=0;
void stop(int) { stopping=1; }
std::int64_t now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
Json read(const fs::path& file) {
    std::ifstream in(file,std::ios::binary);
    if(!in) throw std::runtime_error("cannot read "+file.string());
    return Json::parse(in);
}
void save(const fs::path& path,const Json& state) {
    auto staging=path;
    staging+=".stage";
    std::ofstream out(staging,std::ios::binary|std::ios::trunc);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    out<<state.dump(2)<<'\n';
    out.close();
#ifdef _WIN32
    if(!MoveFileExW(staging.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cannot publish world save");
#else
    fs::rename(staging,path);
#endif
}
std::string identifier(const Json& value) {
    auto key=value.get<std::string>();
    if(key.empty() || key.size()>48 || key.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")!=std::string::npos)
        throw std::runtime_error("invalid identifier");
    return key;
}
class Lock {
public:
    explicit Lock(const fs::path& save) {
        auto path=save;
        path+=".lock";
#ifdef _WIN32
        handle_=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(handle_==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open world lock");
        OVERLAPPED region{};
        if(!LockFileEx(handle_,LOCKFILE_EXCLUSIVE_LOCK|LOCKFILE_FAIL_IMMEDIATELY,0,1,0,&region)) {
            CloseHandle(handle_);
            throw std::runtime_error("world save is locked");
        }
#else
        fd_=open(path.c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600);
        if(fd_<0) throw std::runtime_error("cannot open world lock");
        if(flock(fd_,LOCK_EX|LOCK_NB)!=0) {
            close(fd_);
            throw std::runtime_error("world save is locked");
        }
#endif
    }
    ~Lock() {
#ifdef _WIN32
        CloseHandle(handle_);
#else
        close(fd_);
#endif
    }
    Lock(const Lock&)=delete;
    Lock& operator=(const Lock&)=delete;
private:
#ifdef _WIN32
    HANDLE handle_;
#else
    int fd_;
#endif
};
Json player() { return {{"inventory",Json::object()},{"health",100},{"position",{0,0}}}; }
class Authority {
    using Clock=std::chrono::steady_clock;
    struct Session {
        std::string name;
        Clock::time_point seen=Clock::now(), inputUntil{};
        Vec axes{};
        bool sprint=false;
        std::uint64_t sequence=0;
    };

public:
    Authority(fs::path path,std::string admin,const std::optional<fs::path>& world)
        : path_(std::move(path)),lock_(path_),admin_(std::move(admin)) {
        if(world) {
            level_=std::make_unique<Level>(*world);
            if(level_->studioGameplay) studio_=std::make_unique<reif::net::StudioGameplay>(*level_);
            if(!level_->quest.is_null()) quest_=std::make_unique<reif::net::Quest>(*level_);
            if(!level_->survival.is_null()) survival_=std::make_unique<SurvivalLoop>(*level_,level_->survival);
        }
        const bool existing=fs::exists(path_);
        state_=existing?read(path_):Json{
            {"schemaVersion",1},{"revision",0},{"weather","clear"},{"players",Json::object()},
            {"vehicles",{{"truck",{{"position",{3,4}},{"fuel",80}}}}},
            {"bases",{{"camp",{{"position",{2,2}},{"integrity",100}}}}},
            {"bodies",Json::object()},
            {"items",{{"loot.0",{{"kind","supply"},{"available",true},{"position",{0,1}},
                                    {"respawnMs",4000},{"respawnAt",0}}}}}};
        if(state_.at("schemaVersion")!=1) throw std::runtime_error("unsupported save schema");
        if(level_ && !existing) {
            state_["map"]=level_->fingerprint;
            state_["bases"]["camp"].update({{"position",coordinates(level_->base)},{"level",0}});
            state_["items"]["loot.0"].update({{"position",coordinates(level_->loot)},{"respawnMs",level_->respawnMs}});
        }
        if((level_ && state_.value("map",std::string{})!=level_->fingerprint) || (!level_ && state_.contains("map")))
            throw std::runtime_error("save belongs to a different world; choose a separate save");
        if(!existing && survival_) survival_->seed(state_);
        if(quest_ && !existing) quest_->seed(state_);
        if(quest_) quest_->validate(state_);
        if(studio_) {
            if(existing) studio_->restore(state_.at("studioCheckpoint"));
            else {
                state_["studioCheckpoint"]=studio_->checkpoint();
                state_["items"]=Json::object();
            }
        }
        if(!existing) save(path_,state_);
    }

    void tick() {
        const auto instant=Clock::now();
        if(level_ && instant>=nextTick_) {
            if(instant-nextTick_>std::chrono::milliseconds(150)) nextTick_=instant;
            nextTick_+=std::chrono::milliseconds(50);
            ++tick_;
            simulate(instant);
            if(studio_ && !sessions_.empty()) { studio_->advance(); dirty_=true; }
            if(survival_) {
                std::vector<std::string> active;
                for(const auto& [token,session]:sessions_) active.push_back(session.name);
                std::ranges::sort(active);
                const auto before=state_.at("survival").at("eventNumber");
                dirty_=survival_->step(state_,active) || dirty_;
                if(before!=state_.at("survival").at("eventNumber")) commit(state_);
            }
        }
        auto next=state_;
        bool changed=false;
        for(auto& item:next.at("items")) {
            if(!item.at("available").get<bool>() && item.at("respawnAt").get<std::int64_t>()<=now()) {
                item["available"]=true;
                item["respawnAt"]=0;
                changed=true;
            }
        }
        if(changed || (dirty_ && instant>=nextCheckpoint_)) commit(std::move(next));
    }

    void flush() { if(dirty_) commit(state_); }

    Json command(const Json& request) {
        const auto op=request.at("op").get<std::string>();
        if(op=="connect") return connect(request);
        if(op=="event") return admin(request);
        const auto token=request.at("session").get<std::string>();
        const auto found=sessions_.find(token);
        if(found==sessions_.end()) throw std::runtime_error("invalid session");
        auto& session=found->second;
        session.seen=Clock::now();
        if(op=="state") return reply();
        if(op=="disconnect") {
            flush();
            sessions_.erase(found);
            return {{"ok",true}};
        }
        if(level_ && op=="input") return input(session,request);
        if(studio_ && op=="studio_use") return studioUse(session.name,identifier(request.at("target")));
        if(studio_ && op=="build") return reply(false,"construction is unavailable in Studio mode");
        if(level_ && op=="build") return build(session.name,identifier(request.at("base")));
        if(survival_ && (op=="consume" || op=="stash" || op=="respawn")) {
            auto next=state_;
            if(const auto error=survival_->action(next,session.name,request)) return reply(false,*error);
            if(op=="respawn") session.inputUntil={};
            commit(std::move(next));
            return reply();
        }
        if(quest_ && op=="quest") {
            auto next=state_;
            const auto result=quest_->interact(next,session.name,identifier(request.at("target")));
            if(!result.accepted) return reply(false,result.feedback);
            if(result.changed) commit(std::move(next));
            auto response=reply();
            response["event"]=result.feedback;
            return response;
        }
        if(op!="collect") throw std::runtime_error("unknown operation");
        return collect(session.name,identifier(request.at("item")));
    }

private:
    bool gateClosed() const { return reif::net::Quest::gateClosed(state_); }
    int baseLevel() const { return state_.at("bases").at("camp").value("level",0); }

    Json reply(bool ok=true,const std::string& error={}) const {
        auto state=state_;
        if(level_) {
            auto online=Json::object();
            for(const auto& [token,session]:sessions_) {
                online[session.name]={{"moving",moving_.contains(session.name)},{"sequence",session.sequence}};
            }
            state["multiplayer"]={{"tick",tick_},{"online",online}};
            if(auto stream=level_->streaming(); !stream.is_null())
                state["multiplayer"]["streaming"]=std::move(stream);
        }
        if(studio_) {
            state.erase("studioCheckpoint");
            state["studio"]=studio_->snapshot();
        }
        Json result={{"ok",ok},{"state",std::move(state)}};
        if(!ok) result["error"]=error;
        return result;
    }

    Json studioUse(const std::string& player,const std::string& target) {
        if(state_.at("players").at(player).at("health")==0) return reply(false,"player is dead");
        const auto checkpoint=studio_->checkpoint();
        auto next=state_;
        auto [event,diagnostic]=studio_->interact(next.at("players"),player,target);
        const bool changed=event=="door_opened" || event=="door_closed" || event=="supply_collected" ||
            event=="item_collected" || event=="container_opened" || event=="mission_completed" ||
            event=="npc_hit" || event=="npc_defeated" || event=="hazard_extinguished";
        if(changed) {
            try { commit(std::move(next)); }
            catch(...) { studio_->restore(checkpoint); throw; }
        }
        auto result=changed?reply():reply(false,event);
        result["event"]=event;
        result["diagnostic"]=std::move(diagnostic);
        return result;
    }

    Json connect(const Json& request) {
        const auto name=identifier(request.at("player"));
        if(sessions_.size()>=(level_?level_->spawns.size():128))
            throw std::runtime_error("session limit reached");
        if(level_) {
            if(request.value("map",std::string{})!=level_->fingerprint)
                throw std::runtime_error("client world does not match server world");
            for(const auto& [token,session]:sessions_)
                if(session.name==name) throw std::runtime_error("player already connected");
        }
        if(!state_.at("players").contains(name)) {
            if(state_.at("players").size()>=64) throw std::runtime_error("player limit reached");
            auto next=state_;
            auto actor=player();
            if(level_) {
                auto spawn=level_->spawns[0];
                for(const auto& [token,other]:sessions_) {
                    const auto position=level_->point(state_.at("players").at(other.name).at("position"));
                    if(std::hypot(position.x-spawn.x,position.z-spawn.z)<1.f) spawn=level_->spawns[1];
                }
                actor.update({{"position",coordinates(spawn)},{"yaw",180}});
            }
            if(survival_) survival_->spawn(next,name,level_->point(actor.at("position")),false);
            else next.at("players")[name]=std::move(actor);
            if(quest_) quest_->addPlayer(next,name);
            commit(std::move(next));
        }
        const auto token=std::to_string(random_())+"-"+std::to_string(random_())+"-"+std::to_string(random_());
        sessions_.emplace(token,Session{name});
        auto result=reply();
        result["session"]=token;
        return result;
    }

    Json input(Session& session,const Json& request) {
        const auto& seq=request.at("sequence");
        if(!seq.is_number_unsigned() || seq.get<std::uint64_t>()<=session.sequence)
            throw std::runtime_error("input sequence must increase");
        const auto& axes=request.at("axes");
        if(!axes.is_array() || axes.size()!=2 || !axes[0].is_number() || !axes[1].is_number())
            throw std::runtime_error("axes must be [x,z]");
        const auto x=axes[0].get<float>(),z=axes[1].get<float>();
        if(!std::isfinite(x) || !std::isfinite(z) || std::abs(x)>1 || std::abs(z)>1)
            throw std::runtime_error("axes outside [-1,1]");
        session.sprint=request.value("sprint",false);
        session.sequence=seq.get<std::uint64_t>();
        const Vec direction{x,0,z};
        session.axes=studio::dot(direction,direction)>1 ? studio::unit(direction) : direction;
        session.inputUntil=Clock::now()+std::chrono::milliseconds(300);
        return reply();
    }

    void simulate(Clock::time_point instant) {
        moving_.clear();
        for(auto it=sessions_.begin();it!=sessions_.end();) {
            if(instant-it->second.seen>std::chrono::seconds(15)) {
                it=sessions_.erase(it);
                continue;
            }
            const auto& session=(it++)->second;
            auto& actor=state_.at("players").at(session.name);
            if(actor.at("health")==0 || instant>=session.inputUntil ||
               studio::dot(session.axes,session.axes)<1e-6f) continue;
            const auto old=level_->point(actor.at("position"));
            const auto delta=session.axes*(session.sprint?.25f:.15f);
            const auto next=studio_?studio_->move(old,delta):level_->move(old,delta,baseLevel(),gateClosed());
            const auto yaw=std::atan2(session.axes.x,session.axes.z)*57.2957795f;
            if(next.x!=old.x || next.z!=old.z) {
                actor["position"]=coordinates(next);
                moving_.insert(session.name);
                dirty_=true;
            }
            if(actor["yaw"]!=yaw) {
                actor["yaw"]=yaw;
                dirty_=true;
            }
        }
    }

    Json collect(const std::string& name,const std::string& id) {
        auto next=state_;
        auto& item=next.at("items").at(id);
        if(!item.at("available").get<bool>()) return reply(false,"loot unavailable");
        auto& actor=next.at("players").at(name);
        const auto& a=actor.at("position"); const auto& b=item.at("position");
        const bool near=level_?level_->reachable(level_->point(a),level_->point(b),2.f,baseLevel(),gateClosed()):
            std::hypot(a.at(0).get<float>()-b.at(0).get<float>(),a.at(1).get<float>()-b.at(1).get<float>())<=2.f;
        if(actor.at("health")==0 || !near) return reply(false,"cannot collect from that position");
        auto& inventory=actor.at("inventory");
        const auto kind=item.at("kind").get<std::string>();
        inventory[kind]=inventory.value(kind,0)+1;
        item["available"]=false;
        item["respawnAt"]=now()+item.at("respawnMs").get<std::int64_t>();
        if(survival_) survival_->collect(next,name,id);
        commit(std::move(next));
        return reply();
    }

    Json build(const std::string& name,const std::string& id) {
        if(id!="camp") return reply(false,"unknown base");
        if(baseLevel()!=0) return reply(false,"base already fortified");
        auto next=state_;
        auto& actor=next.at("players").at(name);
        auto& inventory=actor.at("inventory");
        if(actor.at("health")==0 || !level_->reachable(level_->point(actor.at("position")),level_->base,3.5f,0,gateClosed()))
            return reply(false,"base is out of reach");
        if(inventory.value("supply",0)<1) return reply(false,"requires one supply");
        const auto wall=level_->baseWall();
        for(const auto& [token,session]:sessions_) {
            const auto position=level_->point(next.at("players").at(session.name).at("position"));
            if(std::abs(wall.center.x-position.x)<wall.half.x+.26f &&
               std::abs(wall.center.z-position.z)<wall.half.z+.26f)
                return reply(false,"base construction site is occupied");
        }
        inventory["supply"]=inventory.at("supply").get<int>()-1;
        auto& base=next.at("bases").at(id);
        base.update({{"level",1},{"builtBy",name},{"integrity",100}});
        commit(std::move(next));
        return reply();
    }

    void commit(Json next) {
        if(studio_) next["studioCheckpoint"]=studio_->checkpoint();
        next["revision"]=state_.at("revision").get<std::uint64_t>()+1;
        save(path_,next);
        state_=std::move(next);
        dirty_=false;
        nextCheckpoint_=Clock::now()+std::chrono::seconds(1);
    }
    Json admin(const Json& request) {
        if(admin_.empty() || request.value("admin",std::string{})!=admin_) throw std::runtime_error("invalid admin token");
        const auto& event=request.at("event");
        const auto type=event.at("type").get<std::string>();
        auto next=state_;
        if(type=="shutdown") { stopping=1; return {{"ok",true}}; }
        if(type=="weather") {
            const auto weather=event.at("value").get<std::string>();
            if(weather!="clear" && weather!="rain" && weather!="fog") throw std::runtime_error("unsupported weather");
            next["weather"]=weather;
        } else if(type=="respawn") {
            auto& item=next.at("items").at(identifier(event.at("item")));
            item["available"]=true;
            item["respawnAt"]=0;
        } else if(type=="damage") {
            const auto id=identifier(event.at("player"));
            const auto amount=event.at("amount").get<int>();
            if(amount<1 || amount>100) throw std::runtime_error("invalid damage");
            auto& target=next.at("players").at(id);
            if(survival_) {
                survival_->damage(next,id,amount,"admin");
                commit(std::move(next));
                return reply();
            }
            const auto was=target.at("health").get<int>();
            target["health"]=std::max(0,was-amount);
            if(was>0 && target.at("health")==0) {
                next.at("bodies")[id]={{"position",target.at("position")},{"inventory",target.at("inventory")}};
                target["inventory"]=quest_?reif::net::Quest::extractBoundItems(next.at("bodies").at(id).at("inventory")):
                    Json::object();
            }
        } else if(type=="vehicle" || type=="base") {
            const auto condition=event.at("value").get<int>();
            if(condition<0 || condition>100) throw std::runtime_error("invalid condition");
            next.at(type=="vehicle"?"vehicles":"bases").at(identifier(event.at("id")))
                [type=="vehicle"?"fuel":"integrity"]=condition;
        } else throw std::runtime_error("unknown event");
        commit(std::move(next));
        return reply();
    }
    fs::path path_;
    Lock lock_;
    std::string admin_;
    Json state_;
    std::unordered_map<std::string,Session> sessions_;
    std::unordered_set<std::string> moving_;
    std::unique_ptr<Level> level_;
    std::unique_ptr<SurvivalLoop> survival_;
    std::unique_ptr<reif::net::Quest> quest_;
    std::unique_ptr<reif::net::StudioGameplay> studio_;
    Clock::time_point nextTick_=Clock::now(), nextCheckpoint_=Clock::now();
    std::uint64_t tick_=0;
    bool dirty_=false;
    std::random_device random_;
};
}
int main(int argc,char** argv) {
    try {
        const std::string action=argc>1?argv[1]:"";
        if(action=="server" && (argc==5 || (argc>=7 && argc<=8 && std::string_view(argv[5])=="--world"))) {
            const auto port=parsePort(argv[2]);
            const std::string bind=argc==8?argv[7]:"127.0.0.1";
            Authority world(argv[3],argv[4],argc>=7?std::optional<fs::path>(argv[6]):std::nullopt);
            auto server=Socket::listen(port,bind);
            std::signal(SIGINT,stop);
            std::signal(SIGTERM,stop);
            std::cout<<Json({{"ok",true},{"listening",port},{"bind",bind}}).dump()<<std::endl;
            while(!stopping) {
                world.tick();
                if(!server.ready(argc>=7?10:80)) continue;
                auto client=server.accept();
                Json response;
                try { response=world.command(client.read()); }
                catch(const std::exception& error) { response={{"ok",false},{"error",error.what()}}; }
                try { client.write(response); }
                catch(const std::exception&) {} // O cliente pode fechar depois da publicação.
            }
            world.flush();
            return 0;
        }
        if(action=="client" && argc>=5) {
            const std::string op=argv[3];
            Json request{{"op",op}};
            if(op=="connect" && argc==5) request["player"]=argv[4];
            else if((op=="state" || op=="disconnect") && argc==5) request["session"]=argv[4];
            else if(op=="collect" && argc==6) { request["session"]=argv[4]; request["item"]=argv[5]; }
            else if(op=="quest" && argc==6) { request["session"]=argv[4]; request["target"]=argv[5]; }
            else if(op=="event" && argc==6) { request["admin"]=argv[4]; request["event"]=read(argv[5]); }
            else throw std::runtime_error("invalid client arguments");
            auto response=reif::net::request(parsePort(argv[2]),"127.0.0.1",request);
            std::cout<<response.dump(2)<<'\n';
            return response.at("ok").get<bool>()?0:1;
        }
        throw std::runtime_error("use reifnet server PORT SAVE ADMIN [--world MAP [BIND_IPV4]] or reifnet client PORT connect|state|collect|quest|event ...");
    } catch(const std::exception& error) {
        std::cout<<Json({{"ok",false},{"error",error.what()}}).dump()<<'\n';
        return 2;
    }
}
