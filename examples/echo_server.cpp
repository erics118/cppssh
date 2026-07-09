#include <cppssh/server.hpp>
#include <print>

// client that echoes the command back
// run with `ssh -p 2222 localhost <input>`
int main() {
    cppssh::Server server("./echo_host_key");
    server.allow_keyless = true;
    server.handler = [](cppssh::Session& s) {
        s.out() << "you ran: " << s.command();
        s.out() << "\n";
        s.out().flush();
        s.exit(0);
    };
    std::println("echo server on :2222");
    server.listen_and_serve("0.0.0.0:2222");
}
