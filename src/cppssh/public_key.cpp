#include "cppssh/public_key.hpp"

#include "cppssh/error.hpp"

namespace cppssh {

std::string PublicKey::fingerprint() const {
    unsigned char* hash = nullptr;
    size_t hlen = 0;
    if (ssh_get_publickey_hash(key_, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen)
        != 0) {
        throw ssh_error("failed to hash public key");
    }
    char* fp = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, hlen);
    ssh_clean_pubkey_hash(&hash);
    if (fp == nullptr) throw ssh_error("failed to format fingerprint");
    std::string out(fp);
    ssh_string_free_char(fp);
    return out;
}

}  // namespace cppssh
