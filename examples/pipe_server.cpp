#include <cppssh/notify.hpp>
#include <cppssh/server.hpp>
#include <print>
#include <ranges>
#include <string>
#include <unordered_map>

// one topic's rendezvous state, touched only on the event loop thread
struct Topic {
    cppssh::Session* subscriber = nullptr;
    cppssh::Notify<cppssh::Session*> attach;  // subscriber -> publisher
    cppssh::Notify<bool> detach;              // publisher -> subscriber
};

int main() {
    std::unordered_map<std::string, Topic> topics;

    cppssh::Server server("./example_host_key");
    server.allow_keyless = true;
    server.handler = [&topics](cppssh::Session& s) -> cppssh::Task {
        std::vector args =
            s.command() | std::views::split(' ') |
            std::views::transform([](auto r) { return std::string(r.begin(), r.end()); }) |
            std::ranges::to<std::vector>();

        if (args.size() < 2) {
            s.eprintln(
                "Usage:"
                "\n    echo \"msg\" | ssh -p 2223 localhost pub <topic>"
                "\n    ssh -p 2223 localhost sub <topic>");
            s.exit(1);
            co_return;
        }

        std::string command = args[0];
        std::string topic = args[1];

        if (command == "pub") {
            Topic& t = topics[topic];  // default-creates the entry if absent
            s.eprintln("waiting for subscriber to connect");

            // park until a subscriber attaches (buffered if already here);
            // nullptr means we were cancelled (this client disconnected)
            cppssh::Session* sub = co_await t.attach.wait(s);
            if (sub == nullptr) {
                // drop the empty entry we may have created
                if (auto it = topics.find(topic);
                    it != topics.end() && it->second.subscriber == nullptr) {
                    topics.erase(it);
                }
                s.exit(1);
                co_return;
            }

            s.eprintln("subscriber connected");

            // pump publisher stdin to the subscriber's stdout
            for (;;) {
                std::string chunk = co_await s.read();
                if (chunk.empty()) break;  // publisher eof/disconnect

                // liveness recheck: the subscriber may have left between reads
                auto it = topics.find(topic);
                if (it == topics.end() || it->second.subscriber != sub) break;

                sub->write(std::move(chunk));  // same-thread zero-copy relay
            }

            // tell the subscriber we are done, if it is still attached
            if (auto it = topics.find(topic); it != topics.end() && it->second.subscriber == sub) {
                it->second.detach.fire(true);
                s.eprintln("subscriber disconnected");
            }

            s.exit(0);
        } else if (command == "sub") {
            Topic& t = topics[topic];
            if (t.subscriber != nullptr) {
                s.eprintln("topic {} already has a subscriber", topic);
                s.exit(1);
                co_return;
            }

            t.subscriber = &s;
            s.eprintln("waiting for publisher to connect");

            // hand our session to a waiting or future publisher
            t.attach.fire(&s);

            // park until the publisher finishes (true) or we are cancelled (false)
            bool ok = co_await t.detach.wait(s);

            // the subscriber owns teardown of the topic entry
            topics.erase(topic);
            s.exit(ok ? 0 : 1);
        } else {
            s.eprintln("unknown command: {}", command);
            s.exit(1);
        }

        co_return;
    };

    std::println("pubsub server on :2223");
    server.listen_and_serve("0.0.0.0:2223");
}
