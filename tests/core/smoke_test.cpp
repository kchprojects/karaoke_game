#include "karaoke/core/version.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("core exposes the project version") {
    REQUIRE(karaoke::core::version == "0.1.0");
}