#pragma once

#include <libssh/libssh.h>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "cppssh/connection.hpp"
#include "cppssh/handles.hpp"
#include "cppssh/session.hpp"
#include "cppssh/task.hpp"

namespace cppssh {

// one connection's owned state, at a stable heap address so the Session
// reference the coroutine captures and the callback userdata stay valid.
struct LoopEntry {
    Connection conn;
    KeyHandle key;  // owns the authenticated key the Session's PublicKey views
    std::optional<Session> session;
    Task task;

    LoopEntry(SessionHandle s, ChannelHandle c) : conn(std::move(s), std::move(c)) {}

    // build the Session and start the handler coroutine (still suspended)
    void make_handler(std::string command, KeyHandle authed_key,
                      const std::function<Task(Session&)>& handler) {
        key = std::move(authed_key);
        std::optional<PublicKey> pk;
        if (key) pk.emplace(key.get());
        session.emplace(conn, std::move(command), std::move(pk));
        if (handler) task = handler(*session);
    }
};

// single shared event loop: multiplexes every connection through one
// ssh_event, resumes handler coroutines when their stdin arrives or their
// client disconnects, drains output, and finalizes completed connections.
class EventLoop {
   public:
    EventLoop();
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;
    EventLoop(EventLoop&&) = delete;
    EventLoop& operator=(EventLoop&&) = delete;

    // start the loop thread (idempotent)
    void start();
    // request stop, wake the loop, and join
    void stop();

    // hand a ready connection to the loop (called from worker threads)
    void register_entry(std::unique_ptr<LoopEntry> entry);

   private:
    void run(std::stop_token token);
    void drain_registrations();
    void finalize(LoopEntry& e);
    void wake();

    ssh_event event_ = nullptr;
    FdHandle wake_r_;
    FdHandle wake_w_;

    std::mutex reg_mutex_;
    std::vector<std::unique_ptr<LoopEntry>> incoming_;  // guarded

    std::vector<std::unique_ptr<LoopEntry>> active_;  // loop thread only
    std::jthread thread_;
};

}  // namespace cppssh
