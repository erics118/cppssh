#include <condition_variable>
#include <cppssh/server.hpp>
#include <mutex>
#include <print>
#include <ranges>
#include <string>
#include <unordered_map>

struct Handler {
    std::mutex m;
    std::unordered_map<std::string, std::string> mp;
};

int main() {
    Handler handler{};

    cppssh::Server server("./example_host_key");
    server.allow_keyless = true;
    server.handler = [&handler](cppssh::Session& s) {
        std::vector args = s.command() | std::views::split(' ')
                         | std::views::transform([](auto r) {
                               return std::string(r.begin(), r.end());
                           })
                         | std::ranges::to<std::vector>();

        if (args[0] == "write" && args.size() == 3) {
            std::string topic = args[1];
            std::string msg = args[2];

            {
                std::lock_guard lk(handler.m);
                handler.mp[topic] = msg;
            }

            s.println("wrote: {}", msg);
            s.exit(0);
        } else if (args[0] == "read" && args.size() == 2) {
            std::string topic = args[1];

            std::optional<std::string> value;
            {
                std::lock_guard lk(handler.m);
                if (auto it = handler.mp.find(topic); it != handler.mp.end()) {
                    value = it->second;
                }
            }
            if (value.has_value()) {
                s.println("value: {}", *value);
            } else {
                s.println("no value for {}", topic);
            }

            s.exit(0);
        } else if (args[0] == "delete" && args.size() == 2) {
            std::string topic = args[1];

            {
                std::lock_guard lk(handler.m);
                handler.mp.erase(topic);
            }

            s.println("deleted: {}", topic);
            s.exit(0);
        } else {
            s.println(
                "Usage:"
                "\n    ssh -p 2223 localhost write <key> <value>"
                "\n    ssh -p 2223 localhost read <key>"
                "\n    ssh -p 2223 localhost delete <key>");
            s.exit(1);
            return;
        }
    };

    std::println("kv server on :2223");
    server.listen_and_serve("0.0.0.0:2223");
}
