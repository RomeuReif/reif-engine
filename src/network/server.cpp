#include "transport.hpp"
#include <chrono>
#include <cmath>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <unordered_map>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace fs=std::filesystem;
using reif::net::Json;
using reif::net::Socket;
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
public:
    Authority(fs::path path,std::string admin):path_(std::move(path)),lock_(path_),admin_(std::move(admin)) {
        state_=fs::exists(path_)?read(path_):Json{
            {"schemaVersion",1},{"revision",0},{"weather","clear"},{"players",Json::object()},
            {"vehicles",{{"truck",{{"position",{3,4}},{"fuel",80}}}}},
            {"bases",{{"camp",{{"position",{2,2}},{"integrity",100}}}}},
            {"bodies",Json::object()},
            {"items",{{"loot.0",{{"kind","supply"},{"available",true},{"position",{0,1}},
                                    {"respawnMs",4000},{"respawnAt",0}}}}}};
        if(state_.at("schemaVersion")!=1) throw std::runtime_error("unsupported save schema");
        if(!fs::exists(path_)) save(path_,state_);
    }
    void tick() {
        auto next=state_;
        bool changed=false;
        for(auto& item:next.at("items")) {
            if(!item.at("available").get<bool>() && item.at("respawnAt").get<std::int64_t>()<=now()) {
                item["available"]=true;
                item["respawnAt"]=0;
                changed=true;
            }
        }
        if(changed) commit(std::move(next));
    }
    Json command(const Json& request) {
        const auto op=request.at("op").get<std::string>();
        if(op=="connect") {
            const auto name=identifier(request.at("player"));
            if(!state_.at("players").contains(name)) {
                if(state_.at("players").size()>=64) throw std::runtime_error("player limit reached");
                auto next=state_;
                next.at("players")[name]=player();
                commit(std::move(next));
            }
            if(sessions_.size()>=128) throw std::runtime_error("session limit reached");
            const auto token=std::to_string(random_())+"-"+std::to_string(random_())+"-"+std::to_string(random_());
            sessions_[token]=name;
            return {{"ok",true},{"session",token},{"state",state_}};
        }
        if(op=="event") return admin(request);
        const auto token=request.at("session").get<std::string>();
        const auto session=sessions_.find(token);
        if(session==sessions_.end()) throw std::runtime_error("invalid session");
        if(op=="state") return {{"ok",true},{"state",state_}};
        if(op=="disconnect") { sessions_.erase(session); return {{"ok",true}}; }
        if(op!="collect") throw std::runtime_error("unknown operation");
        const auto id=identifier(request.at("item"));
        auto next=state_;
        auto& item=next.at("items").at(id);
        if(!item.at("available").get<bool>()) return {{"ok",false},{"error","loot unavailable"},{"state",state_}};
        auto& actor=next.at("players").at(session->second);
        const auto& a=actor.at("position"); const auto& b=item.at("position");
        if(actor.at("health")==0 || std::hypot(a.at(0).get<float>()-b.at(0).get<float>(),
            a.at(1).get<float>()-b.at(1).get<float>())>2.f) throw std::runtime_error("cannot collect from that position");
        auto& inventory=actor.at("inventory");
        const auto kind=item.at("kind").get<std::string>();
        inventory[kind]=inventory.value(kind,0)+1;
        item["available"]=false;
        item["respawnAt"]=now()+item.at("respawnMs").get<std::int64_t>();
        commit(std::move(next));
        return {{"ok",true},{"state",state_}};
    }
private:
    void commit(Json next) {
        next["revision"]=state_.at("revision").get<std::uint64_t>()+1;
        save(path_,next);
        state_=std::move(next);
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
            const auto was=target.at("health").get<int>();
            target["health"]=std::max(0,was-amount);
            if(was>0 && target.at("health")==0) {
                next.at("bodies")[id]={{"position",target.at("position")},{"inventory",target.at("inventory")}};
                target["inventory"]=Json::object();
            }
        } else if(type=="vehicle" || type=="base") {
            const auto condition=event.at("value").get<int>();
            if(condition<0 || condition>100) throw std::runtime_error("invalid condition");
            next.at(type=="vehicle"?"vehicles":"bases").at(identifier(event.at("id")))
                [type=="vehicle"?"fuel":"integrity"]=condition;
        } else throw std::runtime_error("unknown event");
        commit(std::move(next));
        return {{"ok",true},{"state",state_}};
    }
    fs::path path_;
    Lock lock_;
    std::string admin_;
    Json state_;
    std::unordered_map<std::string,std::string> sessions_;
    std::random_device random_;
};
unsigned port(const char* s) {
    std::size_t used=0;
    const std::string value(s);
    const auto p=std::stoul(value,&used);
    if(used!=value.size() || p==0 || p>65535) throw std::runtime_error("invalid port");
    return unsigned(p);
}
}
int main(int argc,char** argv) {
    try {
        const std::string action=argc>1?argv[1]:"";
        if(action=="server" && argc==5) {
            Authority world(argv[3],argv[4]);
            auto server=Socket::listen(port(argv[2]));
            std::signal(SIGINT,stop);
            std::signal(SIGTERM,stop);
            std::cout<<Json({{"ok",true},{"listening",port(argv[2])}}).dump()<<std::endl;
            while(!stopping) {
                world.tick();
                if(!server.ready(80)) continue;
                auto client=server.accept();
                Json response;
                try { response=world.command(client.read()); }
                catch(const std::exception& error) { response={{"ok",false},{"error",error.what()}}; }
                try { client.write(response); }
                catch(const std::exception&) {} // O cliente pode fechar depois da publicação.
            }
            return 0;
        }
        if(action=="client" && argc>=5) {
            const std::string op=argv[3];
            Json request{{"op",op}};
            if(op=="connect" && argc==5) request["player"]=argv[4];
            else if((op=="state" || op=="disconnect") && argc==5) request["session"]=argv[4];
            else if(op=="collect" && argc==6) { request["session"]=argv[4]; request["item"]=argv[5]; }
            else if(op=="event" && argc==6) { request["admin"]=argv[4]; request["event"]=read(argv[5]); }
            else throw std::runtime_error("invalid client arguments");
            auto socket=Socket::connect(port(argv[2]));
            socket.write(request);
            auto response=socket.read();
            std::cout<<response.dump(2)<<'\n';
            return response.at("ok").get<bool>()?0:1;
        }
        throw std::runtime_error("use reifnet server PORT SAVE ADMIN or reifnet client PORT connect|state|collect|event ...");
    } catch(const std::exception& error) {
        std::cout<<Json({{"ok",false},{"error",error.what()}}).dump()<<'\n';
        return 2;
    }
}
