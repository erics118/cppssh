#include <doctest/doctest.h>
#include <libssh/libssh.h>

#include <chrono>
#include <condition_variable>
#include <cppssh/server.hpp>
#include <filesystem>
#include <future>
#include <thread>

#include "support.hpp"

TEST_CASE("idle handler unparks when the client disconnects") {
    test::TempPath keypath{"disc"};
    cppssh::Server server(keypath.string());
    server.allow_keyless = true;

    std::promise<void> parked_p;
    std::promise<void> returned_p;
    auto parked = parked_p.get_future();
    auto returned = returned_p.get_future();

    server.handler = [&](cppssh::Session& s) {
        auto token = s.stop_token();
        std::mutex m;
        std::condition_variable_any cv;
        std::unique_lock lk(m);

        // signal the wait
        parked_p.set_value();

        // block until the stop is requested
        cv.wait(lk, token, [] { return false; });

        // signal the unpark
        returned_p.set_value();
    };

    // serve the ssh server in a background thread
    server.listen("127.0.0.1:0");
    int port = server.bound_port();
    std::jthread th([&](std::stop_token token) { server.serve(token); });

    ssh_session s = ssh_new();
    REQUIRE(s != nullptr);

    ssh_options_set(s, SSH_OPTIONS_HOST, "127.0.0.1");
    unsigned int p = static_cast<unsigned int>(port);
    ssh_options_set(s, SSH_OPTIONS_PORT, &p);
    int no = 0;
    ssh_options_set(s, SSH_OPTIONS_STRICTHOSTKEYCHECK, &no);
    REQUIRE(ssh_connect(s) == SSH_OK);
    REQUIRE(ssh_userauth_none(s, nullptr) == SSH_AUTH_SUCCESS);

    ssh_channel c = ssh_channel_new(s);
    REQUIRE(c != nullptr);
    REQUIRE(ssh_channel_open_session(c) == SSH_OK);
    REQUIRE(ssh_channel_request_exec(c, "park") == SSH_OK);

    // wait until handler is parked
    REQUIRE(
        parked.wait_for(std::chrono::seconds{1}) == std::future_status::ready);

    // now disconnect, after we know it is parked
    ssh_channel_free(c);
    ssh_disconnect(s);
    ssh_free(s);

    // it should have unparked by now
    CHECK(returned.wait_for(std::chrono::seconds{1})
          == std::future_status::ready);
}
