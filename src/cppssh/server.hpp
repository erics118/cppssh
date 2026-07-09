#pragma once

#include <libssh/libssh.h>
#include <libssh/server.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "cppssh/handles.hpp"
#include "cppssh/host_key.hpp"
#include "cppssh/net.hpp"
#include "cppssh/public_key.hpp"
#include "cppssh/session.hpp"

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
    std::function<void(Session&)> handler;

    // bind + listen; sets bound_port()
    void listen(std::string_view addr);

    uint16_t bound_port() const;

    // blocking accept loop
    void serve();

    // make serve() return
    void stop();

    void listen_and_serve(std::string_view addr);

   private:
    // runs on a per-session thread
    void handle_connection(int fd);

    std::string host_key_path_;
    HostKey host_key_;
    BindHandle bind_;
    std::unique_ptr<Listener> listener_;
    std::atomic<bool> running_{false};
};

}  // namespace cppssh
