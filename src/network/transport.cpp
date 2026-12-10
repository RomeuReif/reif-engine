#include "transport.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace reif::net {
namespace {
#ifdef _WIN32
using Native = SOCKET;
void closeSocket(Native s) { closesocket(s); }
struct Runtime { Runtime() { WSADATA data{}; if(WSAStartup(MAKEWORD(2,2),&data)) throw std::runtime_error("WSAStartup"); } ~Runtime(){WSACleanup();} };
#else
using Native = int;
void closeSocket(Native s) { close(s); }
struct Runtime {};
#endif
void socketRuntime() { static const Runtime runtime; (void)runtime; }
Native fd(SocketHandle s) { return static_cast<Native>(s); }
Socket openSocket() {
    socketRuntime();
    const auto s=::socket(AF_INET,SOCK_STREAM,0);
#ifdef _WIN32
    if(s==INVALID_SOCKET) throw std::runtime_error("socket failed");
#else
    if(s<0) throw std::runtime_error("socket failed");
#endif
    return Socket(SocketHandle(s));
}
sockaddr_in addressOf(unsigned port, std::string_view host) {
    if(port==0 || port>65535) throw std::runtime_error("port outside range");
    sockaddr_in address{};
    address.sin_family=AF_INET;
    if(inet_pton(AF_INET,std::string(host).c_str(),&address.sin_addr)!=1)
        throw std::runtime_error("expected a numeric IPv4 address");
    address.sin_port=htons(static_cast<unsigned short>(port));
    return address;
}
void timeouts(Native s) {
#ifdef _WIN32
    const DWORD value=1500;
#else
    const timeval value{1,500000};
#endif
    for(int key:{SO_RCVTIMEO,SO_SNDTIMEO})
        if(setsockopt(s,SOL_SOCKET,key,reinterpret_cast<const char*>(&value),sizeof(value))!=0)
            throw std::runtime_error("socket timeout setup failed");
}
}
Socket::Socket(SocketHandle value):value_(value) {}
Socket::~Socket() { if(value_!=invalid) closeSocket(fd(value_)); }
Socket::Socket(Socket&& other) noexcept:value_(std::exchange(other.value_,invalid)) {}
Socket& Socket::operator=(Socket&& other) noexcept {
    if(this!=&other) {
        if(value_!=invalid) closeSocket(fd(value_));
        value_=std::exchange(other.value_,invalid);
    }
    return *this;
}
Socket Socket::listen(unsigned port, std::string_view host) {
    auto s=openSocket();
    const int reuse=1;
#ifdef _WIN32
    const auto opt=SO_EXCLUSIVEADDRUSE;
#else
    const auto opt=SO_REUSEADDR;
#endif
    setsockopt(fd(s.value_),SOL_SOCKET,opt,reinterpret_cast<const char*>(&reuse),sizeof(reuse));
    const auto address=addressOf(port,host);
    if(::bind(fd(s.value_),reinterpret_cast<const sockaddr*>(&address),sizeof(address))!=0 ||
       ::listen(fd(s.value_),16)!=0) throw std::runtime_error("cannot listen on "+std::string(host)+":"+std::to_string(port));
    return s;
}
Socket Socket::connect(unsigned port, std::string_view host) {
    auto s=openSocket();
    const auto address=addressOf(port,host);
    if(::connect(fd(s.value_),reinterpret_cast<const sockaddr*>(&address),sizeof(address))!=0)
        throw std::runtime_error("cannot connect to "+std::string(host)+":"+std::to_string(port));
    timeouts(fd(s.value_));
    return s;
}
bool Socket::ready(int milliseconds) const {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd(value_),&set);
    timeval wait{milliseconds/1000,(milliseconds%1000)*1000};
#ifdef _WIN32
    const int count=select(0,&set,nullptr,nullptr,&wait);
#else
    const int count=select(fd(value_)+1,&set,nullptr,nullptr,&wait);
    if(count<0 && errno==EINTR) return false;
#endif
    if(count<0) throw std::runtime_error("select failed");
    return count>0;
}
Socket Socket::accept() const {
    const auto client=::accept(fd(value_),nullptr,nullptr);
#ifdef _WIN32
    if(client==INVALID_SOCKET) throw std::runtime_error("accept failed");
#else
    if(client<0) throw std::runtime_error("accept failed");
#endif
    Socket result{SocketHandle(client)};
    timeouts(client);
    return result;
}
Json Socket::read() const {
    constexpr std::size_t limit=262144;
    std::string input;
    std::array<char,2048> chunk{};
    while(input.size()<limit) {
        const auto count=recv(fd(value_),chunk.data(),int(chunk.size()),0);
        if(count<=0) throw std::runtime_error("message incomplete");
        const std::string_view bytes(chunk.data(),std::size_t(count));
        const auto newline=bytes.find('\n');
        input.append(bytes.substr(0,newline));
        if(input.size()>limit) throw std::runtime_error("message exceeds limit");
        if(newline!=std::string_view::npos) return Json::parse(input);
    }
    throw std::runtime_error("message exceeds limit");
}
void Socket::write(const Json& document) const {
    const auto wire=document.dump()+"\n";
    std::size_t offset=0;
    while(offset<wire.size()) {
#ifdef _WIN32
        constexpr int flags=0;
#else
        constexpr int flags=MSG_NOSIGNAL;
#endif
        const auto sent=send(fd(value_),wire.data()+offset,int(std::min<std::size_t>(wire.size()-offset,8192)),flags);
        if(sent<=0) throw std::runtime_error("message send failed");
        offset+=sent;
    }
}
unsigned parsePort(std::string_view value) {
    unsigned port=0;
    const auto end=value.data()+value.size();
    const auto parsed=std::from_chars(value.data(),end,port);
    if(parsed.ec!=std::errc{} || parsed.ptr!=end || port==0 || port>65535)
        throw std::runtime_error("invalid port");
    return port;
}

Json request(unsigned port,std::string_view host,const Json& document) {
    auto socket=Socket::connect(port,host);
    socket.write(document);
    return socket.read();
}

}
