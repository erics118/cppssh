#include <doctest/doctest.h>

#include <cppssh/server.hpp>
#include <filesystem>
#include <string>
#include <thread>

#include "support.hpp"

TEST_CASE("handler echoes stdin to stdout") {
    auto keypath = test::temp_path("iokey");
    cppssh::Server server(keypath.string());
    server.allow_keyless = true;
    server.handler = [](cppssh::Session& s) {
        std::string line;
        std::getline(s.in(), line);
        s.out() << "got:" << line << "\n";
        s.out().flush();
        s.exit(0);
    };
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::thread th([&] { server.serve(); });

    auto r = test::run_exec(port, "echo", "hello\n");
    REQUIRE(r.has_value());
    CHECK(r->stdout_data == "got:hello\n");
    CHECK(r->exit_state == 0);

    server.stop();
    th.join();
    std::filesystem::remove(keypath);
}

TEST_CASE("large payload round-trips intact") {
    auto keypath = test::temp_path("bigkey");
    cppssh::Server server(keypath.string());
    server.allow_keyless = true;
    server.handler = [](cppssh::Session& s) {
        // copy all stdin to stdout
        s.out() << s.in().rdbuf();
        s.out().flush();
        s.exit(0);
    };
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::thread th([&] { server.serve(); });

    std::string payload(1 << 20, 'x');  // 1 MB
    auto r = test::run_exec(port, "cat", payload);
    REQUIRE(r.has_value());
    CHECK(r->stdout_data.size() == payload.size());
    CHECK(r->stdout_data == payload);

    server.stop();
    th.join();
    std::filesystem::remove(keypath);
}
