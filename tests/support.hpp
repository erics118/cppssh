#pragma once

#include <doctest/doctest.h>
#include <libssh/libssh.h>

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

namespace test {

// a unique temp path that does not yet exist; caller creates/removes
inline std::filesystem::path temp_path(const std::string& stem) {
    auto dir = std::filesystem::temp_directory_path();
    auto p = dir
           / ("cppssh-" + stem + "-" + std::to_string(::getpid()) + "-"
               + std::to_string(std::rand()));
    return p;
}

// RAII of a keypair so it automatically frees
struct Key {
    ssh_key k = nullptr;
    Key() {
        REQUIRE(
            ssh_pki_generate_key(SSH_KEYTYPE_ED25519, nullptr, &k) == SSH_OK);
    }
    ~Key() {
        if (k) ssh_key_free(k);
    }
    Key(const Key&) = delete;
    Key& operator=(const Key&) = delete;
    operator ssh_key() const { return k; }
};

// result of running one exec against a server
struct ExecResult {
    uint32_t exit_state = -1;
    std::string stdout_data;
    std::string stderr_data;
};

// connect to 127.0.0.1:port, optionally authenticating with a private key, then
// runs command, sends std_in data, and collects stdout, stderr, and exit status
inline std::optional<ExecResult> run_exec(int port, const std::string& command,
    const std::string& stdin_data = "", ssh_key privkey = nullptr) {
    ssh_session s = ssh_new();
    if (!s) return std::nullopt;

    ssh_options_set(s, SSH_OPTIONS_HOST, "127.0.0.1");
    unsigned int p = static_cast<unsigned int>(port);
    ssh_options_set(s, SSH_OPTIONS_PORT, &p);
    int no = 0;
    ssh_options_set(s, SSH_OPTIONS_STRICTHOSTKEYCHECK, &no);
    ssh_options_set(s, SSH_OPTIONS_USER, "pipe");

    auto fail = [&](std::optional<ExecResult> r) {
        ssh_disconnect(s);
        ssh_free(s);
        return r;
    };

    if (ssh_connect(s) != SSH_OK) return fail(std::nullopt);

    int auth = privkey ? ssh_userauth_publickey(s, nullptr, privkey)
                       : ssh_userauth_none(s, nullptr);
    if (auth != SSH_AUTH_SUCCESS) return fail(std::nullopt);

    ssh_channel c = ssh_channel_new(s);
    if (!c || ssh_channel_open_session(c) != SSH_OK) return fail(std::nullopt);
    if (ssh_channel_request_exec(c, command.c_str()) != SSH_OK) {
        ssh_channel_free(c);
        return fail(std::nullopt);
    }

    if (!stdin_data.empty()) {
        ssh_channel_write(c, stdin_data.data(), stdin_data.size());
    }
    ssh_channel_send_eof(c);

    ExecResult res;
    char buf[4096];
    for (;;) {
        int n = ssh_channel_read(c, buf, sizeof(buf), 0);  // stdout
        if (n > 0) {
            res.stdout_data.append(buf, static_cast<size_t>(n));
            continue;
        }
        int e = ssh_channel_read(c, buf, sizeof(buf), 1);  // stderr
        if (e > 0) {
            res.stderr_data.append(buf, static_cast<size_t>(e));
            continue;
        }
        if (ssh_channel_is_eof(c)) break;
        if (n < 0 || e < 0) break;
    }

    ssh_channel_get_exit_state(c, &res.exit_state, nullptr, nullptr);
    ssh_channel_close(c);
    ssh_channel_free(c);
    ssh_disconnect(s);
    ssh_free(s);
    return res;
}

}  // namespace test
