#include <arpa/inet.h>
#include <doctest/doctest.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cppssh/net.hpp>

TEST_CASE("parse_addr splits host and port") {
    auto [host, port] = cppssh::parse_addr("127.0.0.1:2222");
    CHECK(host == "127.0.0.1");
    CHECK(port == 2222);
}

TEST_CASE("listen on :0 picks a real port and accepts a connection") {
    cppssh::Listener ln("127.0.0.1:0");
    int port = ln.port();
    CHECK(port > 0);

    // connect a raw client socket
    int c = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(c >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    REQUIRE(
        ::connect(c, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);

    int fd = ln.accept();
    CHECK(fd >= 0);
    ::close(fd);
    ::close(c);
}
