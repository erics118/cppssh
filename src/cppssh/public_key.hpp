#pragma once

#include <libssh/libssh.h>

#include <string>

namespace cppssh {

// non-owning view of an ssh_key
// exposes its openssh fingerprrint
class PublicKey {
   public:
    explicit PublicKey(ssh_key key) : key_(key) {}

    [[nodiscard]] std::string fingerprint() const;
    [[nodiscard]] ssh_key raw() const { return key_; }

   private:
    ssh_key key_ = nullptr;
};

}  // namespace cppssh
