#include "cppssh/net.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>

#include "cppssh/error.hpp"

namespace cppssh {

std::pair<std::string, uint16_t> parse_addr(std::string_view addr) {
    auto colon = addr.rfind(':');
    if (colon == std::string_view::npos) {
        throw ssh_error("address must be in the format host:port");
    }

    std::string host(addr.substr(0, colon));
    auto port_sv = addr.substr(colon + 1);
    if (port_sv.empty()) throw ssh_error("invalid port");
    int port = 0;
    for (char c : port_sv) {
        if (c < '0' || c > '9') throw ssh_error("invalid port");
        port = port * 10 + (c - '0');
        if (port > 65535) throw ssh_error("port out of range");
    }

    return {host, static_cast<uint16_t>(port)};
}

Listener::Listener(std::string_view addr) {
    auto [host, want_port] = parse_addr(addr);

    fd_.reset(::socket(AF_INET, SOCK_STREAM, 0));
    if (!fd_) throw ssh_error("socket() failed");

    int yes = 1;
    ::setsockopt(fd_.get(), SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(want_port);
    if (::inet_pton(AF_INET, host.c_str(), &sa.sin_addr) != 1) {
        throw ssh_error("invalid bind host");
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    if (::bind(fd_.get(), reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) != 0) {
        throw ssh_error("bind() failed");
    }
    if (::listen(fd_.get(), 16) != 0) {
        throw ssh_error("listen() failed");
    }

    sockaddr_in bound{};
    socklen_t len = sizeof(bound);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    if (::getsockname(fd_.get(), reinterpret_cast<sockaddr*>(&bound), &len)
        != 0) {
        throw ssh_error("getsockname() failed");
    }

    port_ = ntohs(bound.sin_port);
}

std::optional<FdHandle> Listener::accept(int timeout_ms) {
    if (timeout_ms >= 0) {
        pollfd pfd{fd_.get(), POLLIN, 0};

        int rc = ::poll(&pfd, 1, timeout_ms);
        // timeout or error
        if (rc <= 0) return std::nullopt;
    }

    FdHandle client(::accept(fd_.get(), nullptr, nullptr));
    if (!client) return std::nullopt;
    return client;
}

}  // namespace cppssh
