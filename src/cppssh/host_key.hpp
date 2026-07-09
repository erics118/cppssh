#pragma once

#include <libssh/libssh.h>

#include <optional>
#include <string>

#include "cppssh/handles.hpp"

namespace cppssh {

// owns a host key
// loads ed25519 key from path or writes a new one
class HostKey {
   public:
    explicit HostKey(const std::string& path);
    ~HostKey() = default;

    HostKey(const HostKey&) = delete;
    HostKey& operator=(const HostKey&) = delete;
    HostKey(HostKey&&) = delete;
    HostKey& operator=(HostKey&&) = delete;

    [[nodiscard]] ssh_key get() const { return key_.get(); }

   private:
    KeyHandle key_;
};

// derives a public key from a private key and exports it as OpenSSH base64
std::optional<std::string> public_key_base64(ssh_key privkey);

}  // namespace cppssh
