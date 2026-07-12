#include <doctest/doctest.h>

#include <cppssh/server.hpp>
#include <string>
#include <thread>

#include "support.hpp"

TEST_CASE("handler echoes stdin to stdout") {
    test::TempPath keypath{"iokey"};
    cppssh::Server server(keypath.string());
    server.allow_keyless = true;
    server.handler = [](cppssh::Session& s) -> cppssh::Task {
        std::string line = co_await s.read();
        // strip trailing newline if present
        if (!line.empty() && line.back() == '\n') line.pop_back();
        s.println("got:{}", line);
        s.exit(0);
    };
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::jthread th([&](std::stop_token token) { server.serve(token); });

    auto r = test::run_exec(port, "echo", "hello\n");
    REQUIRE(r.has_value());
    CHECK(r->stdout_data == "got:hello\n");
    CHECK(r->exit_state == 0);
}

TEST_CASE("large payload round-trips intact") {
    test::TempPath keypath{"bigkey"};
    cppssh::Server server(keypath.string());
    server.allow_keyless = true;
    server.handler = [](cppssh::Session& s) -> cppssh::Task {
        for (;;) {
            std::string chunk = co_await s.read();
            if (chunk.empty()) break;  // eof
            s.out() << chunk;
        }
    };
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::jthread th([&](std::stop_token token) { server.serve(token); });

    std::string payload(1 << 20, 'x');  // 1 MB
    auto r = test::run_exec(port, "cat", payload);
    REQUIRE(r.has_value());
    CHECK(r->stdout_data.size() == payload.size());
    CHECK(r->stdout_data == payload);
}
