#pragma once
#include <cstdint>
#include <string>
#include <nlohmann/json.hpp>

namespace reif::net {
using Json = nlohmann::json;
using SocketHandle = std::uintptr_t;
class Socket {
public:
    explicit Socket(SocketHandle value = invalid);
    ~Socket();
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&)=delete;
    Socket& operator=(const Socket&)=delete;
    static Socket listen(unsigned port);
    static Socket connect(unsigned port);
    bool ready(int milliseconds) const;
    Socket accept() const;
    Json read() const;
    void write(const Json& value) const;
private:
    static constexpr SocketHandle invalid = static_cast<SocketHandle>(-1);
    SocketHandle value_;
};
}
