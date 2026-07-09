#pragma once

#include <libssh/libssh.h>

#include <string>

namespace cppssh {

// owns a host key
// loads ed25519 key from path or writes a new one
class HostKey {
   public:
    explicit HostKey(const std::string& path);
    ~HostKey();

    HostKey(const HostKey&) = delete;
    HostKey& operator=(const HostKey&) = delete;
    HostKey(HostKey&&) = delete;
    HostKey& operator=(HostKey&&) = delete;

    ssh_key get() const { return key_; }

   private:
    ssh_key key_ = nullptr;
};

}  // namespace cppssh

// helper that derives public key from public key and exports it as openssh
// base64 called needsd to free *out with ssh_string_free_char
int ssh_pki_export_privkey_to_pubkey_base64_helper(ssh_key privkey, char** out);
