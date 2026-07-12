#include <doctest/doctest.h>

#include <atomic>
#include <cppssh/server.hpp>
#include <string>
#include <thread>

#include "support.hpp"

TEST_CASE("keyless exec delivers parsed command and exit status") {
    test::TempPath keypath{"srvkey"};
    cppssh::Server server(keypath.string());
    server.allow_keyless = true;

    std::atomic<bool> saw_command{false};
    server.handler = [&](cppssh::Session& s) -> cppssh::Task {
        CHECK(s.command() == "pub +chan");
        saw_command = true;
        co_return;
    };

    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::jthread th([&](std::stop_token token) { server.serve(token); });

    auto r = test::run_exec(port, "pub +chan");
    REQUIRE(r.has_value());
    CHECK(r->exit_state == 0);
    CHECK(saw_command.load());
}
