#include "cppssh/server.hpp"

#include <libssh/callbacks.h>
#include <unistd.h>

#include <string>
#include <thread>

#include "cppssh/error.hpp"

namespace cppssh {

Server::Server(std::string host_key_path)
    : host_key_path_(std::move(host_key_path)), host_key_(host_key_path_) {
    ssh_init();
    bind_ = ssh_bind_new();
    if (!bind_) throw ssh_error("ssh_bind_new failed");

    // IMPORT_KEY takes ownership of the key, so we han it a dup
    // HostKey maintains ownership of the original
    if (ssh_bind_options_set(
            bind_, SSH_BIND_OPTIONS_IMPORT_KEY, ssh_key_dup(host_key_.get()))
        != SSH_OK) {
        throw ssh_error(
            std::string("set host key failed: ") + ssh_get_error(bind_));
    }
}

Server::~Server() {
    if (bind_) ssh_bind_free(bind_);
}

void Server::listen(std::string_view addr) {
    listener_ = std::make_unique<Listener>(addr);
}

uint16_t Server::bound_port() const {
    return listener_ ? listener_->port() : 0;
}

void Server::stop() {
    running_ = false;  // serve()'s accept poll re-checks this and returns
}

void Server::serve() {
    running_ = true;
    while (running_) {
        int fd = listener_->accept(100);  // poll timeout so stop() is noticed
        if (fd < 0) continue;             // timeout or error: re-check running_
        std::thread(&Server::handle_connection, this, fd).detach();
    }
}

void Server::listen_and_serve(std::string_view addr) {
    listen(addr);
    serve();
}

namespace {

// blocking auth loop
// returns true when authenticated, false when errors
bool do_auth(ssh_session session, Server& srv, ssh_key* out_key) {
    for (;;) {
        ssh_message msg = ssh_message_get(session);
        if (!msg) return false;

        if (ssh_message_type(msg) != SSH_REQUEST_AUTH) {
            ssh_message_reply_default(msg);
            ssh_message_free(msg);
            continue;
        }

        int sub = ssh_message_subtype(msg);
        if (sub == SSH_AUTH_METHOD_NONE && srv.allow_keyless) {
            ssh_message_auth_reply_success(msg, 0);
            ssh_message_free(msg);
            return true;
        }
        if (sub == SSH_AUTH_METHOD_PUBLICKEY && srv.public_key_handler) {
            ssh_key key = ssh_message_auth_pubkey(msg);
            PublicKey pk(key);
            if (!srv.public_key_handler(pk)) {
                ssh_message_auth_set_methods(
                    msg, SSH_AUTH_METHOD_PUBLICKEY
                             | (srv.allow_keyless ? SSH_AUTH_METHOD_NONE : 0));
                ssh_message_reply_default(msg);
                ssh_message_free(msg);
                continue;
            }
            if (ssh_message_auth_publickey_state(msg)
                == SSH_PUBLICKEY_STATE_NONE) {
                // probe: tell the client this key is acceptable, ask it to sign
                ssh_message_auth_reply_pk_ok_simple(msg);
                ssh_message_free(msg);
                continue;
            }
            // signed and valid
            *out_key = ssh_key_dup(key);
            ssh_message_auth_reply_success(msg, 0);
            ssh_message_free(msg);
            return true;
        }

        ssh_message_auth_set_methods(
            msg, (srv.public_key_handler ? SSH_AUTH_METHOD_PUBLICKEY : 0)
                     | (srv.allow_keyless ? SSH_AUTH_METHOD_NONE : 0));
        ssh_message_reply_default(msg);
        ssh_message_free(msg);
    }
}

// wait for a session-channel open
ssh_channel get_channel(ssh_session session) {
    for (;;) {
        ssh_message msg = ssh_message_get(session);
        if (!msg) return nullptr;
        if (ssh_message_type(msg) == SSH_REQUEST_CHANNEL_OPEN
            && ssh_message_subtype(msg) == SSH_CHANNEL_SESSION) {
            ssh_channel chan =
                ssh_message_channel_request_open_reply_accept(msg);
            ssh_message_free(msg);
            return chan;
        }
        ssh_message_reply_default(msg);
        ssh_message_free(msg);
    }
}

// wait for an exec request on the channel
std::string get_exec(ssh_session session) {
    for (;;) {
        ssh_message msg = ssh_message_get(session);
        if (!msg) return {};
        if (ssh_message_type(msg) == SSH_REQUEST_CHANNEL
            && ssh_message_subtype(msg) == SSH_CHANNEL_REQUEST_EXEC) {
            std::string cmd = ssh_message_channel_request_command(msg);
            ssh_message_channel_request_reply_success(msg);
            ssh_message_free(msg);
            return cmd;
        }
        ssh_message_reply_default(msg);
        ssh_message_free(msg);
    }
}

}  // namespace

void Server::handle_connection(int fd) {
    ssh_session session = ssh_new();
    if (!session) {
        ::close(fd);
        return;
    }

    ssh_key accepted_key = nullptr;
    ssh_channel channel = nullptr;

    if (ssh_bind_accept_fd(bind_, session, fd) != SSH_OK) goto cleanup;
    if (ssh_handle_key_exchange(session) != SSH_OK) goto cleanup;
    if (!do_auth(session, *this, &accepted_key)) goto cleanup;

    channel = get_channel(session);
    if (!channel) goto cleanup;

    {
        std::string cmd = get_exec(session);
        if (cmd.empty()) goto cleanup;

        std::optional<PublicKey> key;
        if (accepted_key) key.emplace(accepted_key);

        Session s(channel, cmd, key);
        if (handler) handler(s);
        s.exit(0);
    }

cleanup:
    if (channel) {
        ssh_channel_free(channel);
    }
    if (accepted_key) ssh_key_free(accepted_key);
    ssh_disconnect(session);
    ssh_free(session);
    ::close(fd);
}

}  // namespace cppssh
