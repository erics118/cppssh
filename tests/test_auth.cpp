#include <doctest/doctest.h>

#include <cppssh/public_key.hpp>
#include <cppssh/server.hpp>
#include <filesystem>
#include <string>
#include <thread>

#include "support.hpp"

TEST_CASE("public key is accepted and its fingerprint reaches the handler") {
    auto keypath = test::temp_path("authkey");
    cppssh::Server server(keypath.string());
    server.public_key_handler = [](const cppssh::PublicKey&) { return true; };

    std::string seen_fp;
    server.handler = [&](cppssh::Session& s) {
        if (auto k = s.public_key()) seen_fp = k->fingerprint();
        s.exit(0);
    };
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::thread th([&] { server.serve(); });

    // client key + its expected fingerprint
    auto client_key = test::make_key();
    std::string want_fp = cppssh::PublicKey(client_key.get()).fingerprint();

    auto r = test::run_exec(port, "pub secret", "", client_key.get());
    REQUIRE(r.has_value());
    CHECK(r->exit_state == 0);
    CHECK(seen_fp == want_fp);

    server.stop();
    th.join();
    std::filesystem::remove(keypath);
}

TEST_CASE("rejected key with keyless disabled cannot connect") {
    auto keypath = test::temp_path("rejkey");
    cppssh::Server server(keypath.string());
    server.public_key_handler = [](const cppssh::PublicKey&) { return false; };
    server.allow_keyless = false;
    server.handler = [](cppssh::Session& s) { s.exit(0); };
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::thread th([&] { server.serve(); });

    auto client_key = test::make_key();
    auto r = test::run_exec(port, "pub secret", "", client_key.get());

    // auth failed, so nullopt
    CHECK_FALSE(r.has_value());

    server.stop();
    th.join();
    std::filesystem::remove(keypath);
}
