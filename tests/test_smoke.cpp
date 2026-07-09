#include <doctest/doctest.h>

#include <cppssh/error.hpp>

TEST_CASE("ssh_error carries its message") {
    try {
        throw cppssh::ssh_error("boom");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()) == "boom");
    }
}
