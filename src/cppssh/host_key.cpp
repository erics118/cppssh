#include "cppssh/host_key.hpp"

#include <libssh/libssh.h>
#include <sys/stat.h>

#include <filesystem>

#include "cppssh/error.hpp"

namespace cppssh {

HostKey::~HostKey() {
    if (key_) ssh_key_free(key_);
}

HostKey::HostKey(const std::string& path) {
    if (std::filesystem::exists(path)) {
        if (ssh_pki_import_privkey_file(
                path.c_str(), nullptr, nullptr, nullptr, &key_)
            != SSH_OK) {
            throw ssh_error("failed to load host key: " + path);
        }
        return;
    }

    if (ssh_pki_generate_key(SSH_KEYTYPE_ED25519, nullptr, &key_) != SSH_OK) {
        throw ssh_error("failed to generate host key");
    }

    // ed25519 keys have to be written in OpenSSH format
    if (ssh_pki_export_privkey_file_format(key_, nullptr, nullptr, nullptr,
            path.c_str(), SSH_FILE_FORMAT_OPENSSH)
        != SSH_OK) {
        ssh_key_free(key_);
        key_ = nullptr;
        throw ssh_error("failed to write host key: " + path);
    }
    ::chmod(path.c_str(), 0600);
}

}  // namespace cppssh

int ssh_pki_export_privkey_to_pubkey_base64_helper(
    ssh_key privkey, char** out) {
    ssh_key pub = nullptr;
    if (ssh_pki_export_privkey_to_pubkey(privkey, &pub) != SSH_OK) return -1;
    int rc = ssh_pki_export_pubkey_base64(pub, out);
    ssh_key_free(pub);
    return rc == SSH_OK ? 0 : -1;
}
