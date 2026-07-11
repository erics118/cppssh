#pragma once

#include <doctest/doctest.h>
#include <libssh/libssh.h>

#include <cppssh/handles.hpp>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

namespace test {

namespace {

// a unique temp path that does not yet exist; caller creates/removes
inline std::filesystem::path temp_path(const std::string& stem) {
    auto dir = std::filesystem::temp_directory_path();
    auto p = dir / ("cppssh-" + stem + "-" + std::to_string(::getpid()) + "-" +
                    std::to_string(std::rand()));
    return p;
}

}  // namespace

// RAII wrapper for a temp path that is removed on destruction
class TempPath {
   private:
    std::filesystem::path path;

   public:
    TempPath(const std::string& stem) : path(temp_path(stem)) {}
    ~TempPath() {
        // doesn't throw
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    TempPath(const TempPath&) = delete;
    TempPath& operator=(const TempPath&) = delete;
    TempPath(TempPath&&) = default;
    TempPath& operator=(TempPath&&) = default;

    // to string function
    [[nodiscard]] std::string string() const { return path.string(); }

    // convert to path overload
    operator const std::filesystem::path&() const { return path; }
};

// a freshly generated ed25519 keypair
inline cppssh::KeyHandle make_key() {
    ssh_key k = nullptr;
    REQUIRE(ssh_pki_generate_key(SSH_KEYTYPE_ED25519, nullptr, &k) == SSH_OK);
    return cppssh::KeyHandle(k);
}

// result of running one exec against a server
struct ExecResult {
    uint32_t exit_state = -1;
    std::string stdout_data;
    std::string stderr_data;
};

// connect to 127.0.0.1:port, optionally authenticating with a private key, then
// runs command, sends std_in data, and collects stdout, stderr, and exit status
inline std::optional<ExecResult> run_exec(int port, const std::string& command,
                                          const std::string& stdin_data = "",
                                          ssh_key privkey = nullptr) {
    cppssh::SessionHandle s(ssh_new());
    if (!s) return std::nullopt;

    ssh_options_set(s.get(), SSH_OPTIONS_HOST, "127.0.0.1");
    unsigned int p = static_cast<unsigned int>(port);
    ssh_options_set(s.get(), SSH_OPTIONS_PORT, &p);

    int no = 0;
    ssh_options_set(s.get(), SSH_OPTIONS_STRICTHOSTKEYCHECK, &no);
    ssh_options_set(s.get(), SSH_OPTIONS_USER, "pipe");

    if (ssh_connect(s.get()) != SSH_OK) return std::nullopt;

    int auth = privkey ? ssh_userauth_publickey(s.get(), nullptr, privkey)
                       : ssh_userauth_none(s.get(), nullptr);
    if (auth != SSH_AUTH_SUCCESS) return std::nullopt;

    cppssh::ChannelHandle c(ssh_channel_new(s.get()));
    if (!c || ssh_channel_open_session(c.get()) != SSH_OK) return std::nullopt;
    if (ssh_channel_request_exec(c.get(), command.c_str()) != SSH_OK) {
        return std::nullopt;
    }

    if (!stdin_data.empty()) {
        ssh_channel_write(c.get(), stdin_data.data(), stdin_data.size());
    }
    ssh_channel_send_eof(c.get());

    ExecResult res;
    char buf[4096];
    for (;;) {
        int n = ssh_channel_read(c.get(), buf, sizeof(buf), 0);  // stdout
        if (n > 0) {
            res.stdout_data.append(buf, static_cast<size_t>(n));
            continue;
        }
        int e = ssh_channel_read(c.get(), buf, sizeof(buf), 1);  // stderr
        if (e > 0) {
            res.stderr_data.append(buf, static_cast<size_t>(e));
            continue;
        }
        if (ssh_channel_is_eof(c.get())) break;
        if (n < 0 || e < 0) break;
    }

    ssh_channel_get_exit_state(c.get(), &res.exit_state, nullptr, nullptr);
    ssh_channel_close(c.get());
    return res;
}

}  // namespace test
