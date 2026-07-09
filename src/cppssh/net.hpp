#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace cppssh {

// split "host:port" into {host, port}
// throws ssh_error on malformed input
std::pair<std::string, uint16_t> parse_addr(std::string_view addr);

// a bound, listening TCP socket
// binding "host:0" chooses an ephemeral port
class Listener {
   public:
    explicit Listener(std::string_view addr);
    ~Listener();

    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;
    Listener(Listener&&) = delete;
    Listener& operator=(Listener&&) = delete;

    uint16_t port() const { return port_; }

    // returns the accepted client fd
    // returns -1 on error or when no connection arrives within timeout
    int accept(int timeout_ms = -1);

   private:
    int fd_ = -1;
    uint16_t port_ = 0;
};

}  // namespace cppssh
