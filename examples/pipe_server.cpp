#include <condition_variable>
#include <cppssh/server.hpp>
#include <mutex>
#include <print>
#include <ranges>
#include <string>
#include <unordered_map>

struct Handler {
    std::mutex m;
    std::condition_variable_any cv;
    // map of topics to waiting subscribers
    std::unordered_map<std::string, cppssh::Session*> subs;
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

        if (args.size() < 2) {
            s.println(
                "Usage:"
                "\n    echo \"msg\" | ssh -p 2223 localhost pub <topic>"
                "\n    ssh -p 2223 localhost sub <topic>");
            s.exit(1);
            return;
        }

        std::string command = args[0];
        std::string topic = args[1];

        if (command == "pub") {
            s.println("waiting for subscriber to connect");

            cppssh::Session* sub;

            {
                std::unique_lock lk(handler.m);

                // notify all then wait for a subscriber to connect
                handler.cv.notify_all();
                bool rv = handler.cv.wait(lk, s.stop_token(),
                    [&handler, topic] { return handler.subs.contains(topic); });

                if (!rv) {
                    s.println("publisher exited before subscriber connected");
                    s.exit(1);
                    return;
                }

                s.println("subscriber connected");

                // grab the subscriber's session pointer
                sub = handler.subs[topic];
            }

            // send data to subscriber
            std::array<char, 4096> buf{};
            for (;;) {
                // read from publisher stdin
                s.in().read(buf.data(), buf.size());
                auto n = s.in().gcount();

                // eof
                if (n == 0) break;

                {
                    std::lock_guard lk(handler.m);
                    auto it = handler.subs.find(topic);

                    // subscriber left
                    if (it == handler.subs.end() || it->second != sub) break;

                    // write data
                    sub->out().write(buf.data(), n);
                }
            }

            {
                std::lock_guard lk(handler.m);
                auto it = handler.subs.find(topic);

                // subscriber left
                if (it != handler.subs.end() && it->second == sub) {
                    handler.subs.erase(it);
                    handler.cv.notify_all();
                    s.println("subscriber disconnected");
                }
            }

            s.exit(0);
        } else if (command == "sub") {
            std::unique_lock lk(handler.m);

            if (handler.subs.contains(topic)) {
                s.println("topic {} already has a subscriber", topic);
                s.exit(1);
                return;
            }

            s.println("waiting for publisher to connect");
            // register the topic and session pointer
            handler.subs[topic] = &s;
            handler.cv.notify_all();

            // wait for stop token or if publisher signals finish (by removing
            // from map)
            bool rv = handler.cv.wait(lk, s.stop_token(),
                [&handler, topic] { return !handler.subs.contains(topic); });

            // stop token was triggered, so we need to remove sub from map
            if (!rv) {
                handler.subs.erase(topic);
                s.exit(1);
                return;
            }

            s.exit(0);
        } else {
            s.println("unknown command: {}", command);
        }
    };

    std::println("pubsub server on :2223");
    server.listen_and_serve("0.0.0.0:2223");
}
