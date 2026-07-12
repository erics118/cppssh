#include <cppssh/server.hpp>
#include <print>

// client that echoes the command back
// run with `ssh -p 2223 localhost <input>`
int main() {
    cppssh::Server server("./example_host_key");
    server.allow_keyless = true;
    server.handler = [](cppssh::Session& s) -> cppssh::Task {
        s.println("you ran: {}", s.command());
        s.exit(0);
        co_return;
    };
    std::println("echo server on :2223");
    server.listen_and_serve("0.0.0.0:2223");
}
