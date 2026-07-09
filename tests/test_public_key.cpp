#include <doctest/doctest.h>
#include <libssh/libssh.h>

#include <cppssh/public_key.hpp>
#include <string>

TEST_CASE("fingerprint has SHA256: prefix and is stable") {
    ssh_key key = nullptr;
    REQUIRE(ssh_pki_generate_key(SSH_KEYTYPE_ED25519, nullptr, &key) == SSH_OK);

    cppssh::PublicKey pk(key);
    auto fp = pk.fingerprint();

    // starts with 'SHA256:'
    CHECK(fp.rfind("SHA256:", 0) == 0);

    // fingerprint is stable
    CHECK(pk.fingerprint() == fp);

    ssh_key_free(key);
}
