#include <doctest/doctest.h>
#include <libssh/libssh.h>

#include <cppssh/host_key.hpp>
#include <filesystem>

#include "support.hpp"

TEST_CASE("host key is generated when missing and stable across loads") {
    auto path = test::temp_path("hostkey");
    std::filesystem::remove(path);

    cppssh::HostKey k1(path.string());
    CHECK(std::filesystem::exists(path));

    // second load, existing file
    cppssh::HostKey k2(path.string());

    // same key should have same public-key base64
    char* b1 = nullptr;
    char* b2 = nullptr;
    REQUIRE(ssh_pki_export_privkey_to_pubkey_base64_helper(k1.get(), &b1) == 0);
    REQUIRE(ssh_pki_export_privkey_to_pubkey_base64_helper(k2.get(), &b2) == 0);
    CHECK(std::string(b1) == std::string(b2));
    ssh_string_free_char(b1);
    ssh_string_free_char(b2);

    std::filesystem::remove(path);
}
