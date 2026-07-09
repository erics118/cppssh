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
    auto b1 = cppssh::public_key_base64(k1.get());
    auto b2 = cppssh::public_key_base64(k2.get());
    REQUIRE(b1.has_value());
    REQUIRE(b2.has_value());
    CHECK(*b1 == *b2);

    std::filesystem::remove(path);
}
