#include "cppssh/host_key.hpp"

#include <libssh/libssh.h>
#include <sys/stat.h>

#include <filesystem>

#include "cppssh/error.hpp"

namespace cppssh {

HostKey::HostKey(const std::string& path) {
    if (std::filesystem::exists(path)) {
        ssh_key key = nullptr;
        if (ssh_pki_import_privkey_file(
                path.c_str(), nullptr, nullptr, nullptr, &key)
            != SSH_OK) {
            throw ssh_error("failed to load host key: " + path);
        }
        key_.reset(key);
        return;
    }

    ssh_key key = nullptr;
    if (ssh_pki_generate_key(SSH_KEYTYPE_ED25519, nullptr, &key) != SSH_OK) {
        throw ssh_error("failed to generate host key");
    }
    key_.reset(key);

    // ed25519 keys have to be written in OpenSSH format
    if (ssh_pki_export_privkey_file_format(key_.get(), nullptr, nullptr,
            nullptr, path.c_str(), SSH_FILE_FORMAT_OPENSSH)
        != SSH_OK) {
        key_.reset();
        throw ssh_error("failed to write host key: " + path);
    }
    ::chmod(path.c_str(), 0600);
}

std::optional<std::string> public_key_base64(ssh_key privkey) {
    ssh_key pub = nullptr;
    if (ssh_pki_export_privkey_to_pubkey(privkey, &pub) != SSH_OK) {
        return std::nullopt;
    }
    KeyHandle pub_key(pub);

    char* out = nullptr;
    if (ssh_pki_export_pubkey_base64(pub, &out) != SSH_OK) {
        return std::nullopt;
    }

    std::string result(out);
    ssh_string_free_char(out);
    return result;
}

}  // namespace cppssh
