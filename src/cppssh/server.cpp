#include "cppssh/server.hpp"

#include <libssh/callbacks.h>

#include <optional>
#include <string>
#include <thread>

#include "cppssh/connection.hpp"
#include "cppssh/error.hpp"
#include "cppssh/event_loop.hpp"

namespace cppssh {

Server::Server(std::string host_key_path)
    : host_key_path_(std::move(host_key_path)), host_key_(host_key_path_) {
    ssh_init();
    bind_.reset(ssh_bind_new());
    if (!bind_) throw ssh_error("ssh_bind_new failed");

    // IMPORT_KEY takes ownership of the key, so we hand it a dup
    // HostKey maintains ownership of the original
    KeyHandle imported_key(ssh_key_dup(host_key_.get()));
    if (ssh_bind_options_set(bind_.get(), SSH_BIND_OPTIONS_IMPORT_KEY, imported_key.get()) !=
        SSH_OK) {
        throw ssh_error(std::string("set host key failed: ") + ssh_get_error(bind_.get()));
    }
    imported_key.release();
}

void Server::listen(std::string_view addr) { listener_ = std::make_unique<Listener>(addr); }

uint16_t Server::bound_port() const { return listener_ ? listener_->port() : 0; }

void Server::stop() {
    stop_source_.request_stop();  // the token serve() polls goes stop-requested
}

// NOLINTNEXTLINE(performance-unnecessary-value-param)
void Server::serve(std::stop_token token) {
    loop_.start();

    while (!token.stop_requested()) {
        // poll timeout so stop is noticed
        // TODO: maybe replace with self-pipe
        auto fd = listener_->accept(100);

        // timeout or error: re-check the token
        if (!fd) continue;

        // we use a thread not a jthread so it doesn't automatically join on
        // scope exit
        std::thread(&Server::handle_connection, this, fd->release()).detach();
    }
}

void Server::serve() {
    // reset so a server can be served again after a previous stop()
    if (stop_source_.stop_requested()) stop_source_ = std::stop_source{};
    serve(stop_source_.get_token());
}

void Server::listen_and_serve(std::string_view addr) {
    listen(addr);
    serve();
}

namespace {

enum class AuthDecision : uint8_t { cont, accepted, failed };

struct AuthResult {
    AuthDecision decision;
    KeyHandle key;
};

int auth_methods(const Server& srv) {
    return static_cast<int>((srv.public_key_handler ? SSH_AUTH_METHOD_PUBLICKEY : 0u) |
                            (srv.allow_keyless ? SSH_AUTH_METHOD_NONE : 0u));
}

void reject_auth(ssh_message msg, const Server& srv) {
    ssh_message_auth_set_methods(msg, auth_methods(srv));
    ssh_message_reply_default(msg);
}

AuthResult accept_keyless(ssh_message msg) {
    ssh_message_auth_reply_success(msg, 0);
    return {AuthDecision::accepted, KeyHandle{}};
}

AuthResult handle_public_key_auth(ssh_message msg, Server& srv) {
    ssh_key key = ssh_message_auth_pubkey(msg);
    PublicKey pk(key);
    if (!srv.public_key_handler(pk)) {
        reject_auth(msg, srv);
        return {AuthDecision::cont, KeyHandle{}};
    }

    if (ssh_message_auth_publickey_state(msg) == SSH_PUBLICKEY_STATE_NONE) {
        // probe: tell the client this key is acceptable, ask it to sign
        ssh_message_auth_reply_pk_ok_simple(msg);
        return {AuthDecision::cont, KeyHandle{}};
    }

    // signed and valid
    KeyHandle accepted_key(ssh_key_dup(key));
    if (!accepted_key) {
        return {AuthDecision::failed, KeyHandle{}};
    }

    ssh_message_auth_reply_success(msg, 0);
    return {AuthDecision::accepted, std::move(accepted_key)};
}

// blocking auth loop
// returns nullopt on error/auth failure
std::optional<KeyHandle> do_auth(ssh_session session, Server& srv) {
    for (;;) {
        MessageHandle msg(ssh_message_get(session));
        if (!msg) return std::nullopt;

        if (ssh_message_type(msg.get()) != SSH_REQUEST_AUTH) {
            ssh_message_reply_default(msg.get());
            continue;
        }

        int sub = ssh_message_subtype(msg.get());
        AuthResult result{AuthDecision::cont, KeyHandle{}};
        if (sub == SSH_AUTH_METHOD_NONE && srv.allow_keyless) {
            result = accept_keyless(msg.get());
        } else if (sub == SSH_AUTH_METHOD_PUBLICKEY && srv.public_key_handler) {
            result = handle_public_key_auth(msg.get(), srv);
        } else {
            reject_auth(msg.get(), srv);
        }

        if (result.decision == AuthDecision::accepted) {
            return std::move(result.key);
        }
        if (result.decision == AuthDecision::failed) {
            return std::nullopt;
        }
    }
}

// wait for a session-channel open
ChannelHandle get_channel(ssh_session session) {
    for (;;) {
        MessageHandle msg(ssh_message_get(session));
        if (!msg) return ChannelHandle{};
        if (ssh_message_type(msg.get()) == SSH_REQUEST_CHANNEL_OPEN &&
            ssh_message_subtype(msg.get()) == SSH_CHANNEL_SESSION) {
            ssh_channel chan = ssh_message_channel_request_open_reply_accept(msg.get());
            return ChannelHandle(chan);
        }
        ssh_message_reply_default(msg.get());
    }
}

// wait for an exec request on the channel
std::optional<std::string> get_exec(ssh_session session) {
    for (;;) {
        MessageHandle msg(ssh_message_get(session));
        if (!msg) return std::nullopt;
        if (ssh_message_type(msg.get()) == SSH_REQUEST_CHANNEL &&
            ssh_message_subtype(msg.get()) == SSH_CHANNEL_REQUEST_EXEC) {
            std::string cmd = ssh_message_channel_request_command(msg.get());
            ssh_message_channel_request_reply_success(msg.get());
            return cmd;
        }
        ssh_message_reply_default(msg.get());
    }
}

}  // namespace

void Server::handle_connection(int fd) {
    FdHandle client_fd(fd);
    SessionHandle session(ssh_new());
    if (!session) return;

    if (ssh_bind_accept_fd(bind_.get(), session.get(), client_fd.get()) != SSH_OK) {
        return;
    }
    // the session's socket owns the fd now and closes it on session free;
    // keeping our handle would close it while the event loop still uses it
    client_fd.release();
    if (ssh_handle_key_exchange(session.get()) != SSH_OK) return;
    auto auth_key = do_auth(session.get(), *this);
    if (!auth_key) return;
    KeyHandle accepted_key = std::move(*auth_key);

    ChannelHandle channel = get_channel(session.get());
    if (!channel) return;

    auto entry = std::make_unique<LoopEntry>(std::move(session), std::move(channel));

    // build the entry directly at its final heap address
    // registers callback as early as possible so stdin is captured
    auto cmd = get_exec(entry->conn.session());
    if (!cmd) return;

    // // construct connection before reading exec request so stdin is captured
    // Connection conn(std::move(session), std::move(channel));
    //
    // auto cmd = get_exec(conn.session());
    // if (!cmd) return;

    entry->make_handler(std::move(*cmd), std::move(accepted_key), handler);
    loop_.register_entry(std::move(entry));
}

}  // namespace cppssh
