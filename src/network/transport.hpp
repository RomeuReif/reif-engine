#pragma once
#include <cstdint>
#include <string>
#include <string_view>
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
    static Socket listen(unsigned port, std::string_view host="127.0.0.1");
    static Socket connect(unsigned port, std::string_view host="127.0.0.1");
    bool ready(int milliseconds) const;
    Socket accept() const;
    Json read() const;
    void write(const Json& value) const;
private:
    static constexpr SocketHandle invalid = static_cast<SocketHandle>(-1);
    SocketHandle value_;
};
unsigned parsePort(std::string_view port);
Json request(unsigned port, std::string_view host, const Json& document);
}
