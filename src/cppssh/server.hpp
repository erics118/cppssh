#pragma once

#include <libssh/libssh.h>
#include <libssh/server.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>

#include "cppssh/event_loop.hpp"
#include "cppssh/handles.hpp"
#include "cppssh/host_key.hpp"
#include "cppssh/net.hpp"
#include "cppssh/public_key.hpp"
#include "cppssh/session.hpp"
#include "cppssh/task.hpp"

namespace cppssh {

class Server {
   public:
    explicit Server(std::string host_key_path);
    ~Server() = default;

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;
    Server(Server&&) = delete;
    Server& operator=(Server&&) = delete;

    // called once per offered public key; return true to accept it for auth
    // NOLINTNEXTLINE(*-non-private-member-variables-in-classes)
    std::function<bool(const PublicKey&)> public_key_handler;

    // allow clients that present no key
    // NOLINTNEXTLINE(*-non-private-member-variables-in-classes)
    bool allow_keyless = false;

    // invoked on the session's own thread once auth and exec succeed
    // NOLINTNEXTLINE(*-non-private-member-variables-in-classes)
    std::function<Task(Session&)> handler;

    // bind + listen; sets bound_port()
    void listen(std::string_view addr);

    [[nodiscard]] uint16_t bound_port() const;

    // blocking accept loop, runs until stop()
    void serve();

    // locking accept loop, runs until the token is stop-requested
    // lets a jthread cancel it on destruction
    void serve(std::stop_token token);

    // make the no-arg serve() return
    void stop();

    void listen_and_serve(std::string_view addr);

   private:
    // runs on a per-session thread
    void handle_connection(int fd);

    std::string host_key_path_;
    HostKey host_key_;
    BindHandle bind_;
    std::unique_ptr<Listener> listener_;
    std::stop_source stop_source_;
    EventLoop loop_;
};

}  // namespace cppssh
