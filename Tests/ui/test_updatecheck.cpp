#include "catch.hpp"
#include "ui/tray/UpdateCheck.h"
#include "version.h"

using namespace UpdateCheck;

TEST_CASE("The tray only shows completed checks with a newer version", "[updates]") {
    CHECK(newerVersionLabel({}).empty());
    CHECK(newerVersionLabel({1, 0, 0, 0}).empty());
    CHECK(newerVersionLabel({PRODUCT_VERSION}).empty());
    CHECK(newerVersionLabel({99, 1, 1, 1}) == L"v99.1.1.1");
}

TEST_CASE("Only published stable GitHub releases enter version comparison", "[updates]") {
    CHECK_FALSE(stableVersion(R"({"draft":false,"prerelease":true,"tag_name":"v99.1.1.1"})"));
    CHECK_FALSE(stableVersion(R"({"draft":true,"prerelease":false,"tag_name":"v99.1.1.1"})"));
    CHECK_FALSE(stableVersion(R"({"draft":false,"tag_name":"v99.1.1.1"})"));
    CHECK_FALSE(stableVersion("invalid"));
    CHECK_FALSE(stableVersion(R"({"draft":false,"prerelease":false,"tag_name":"pre-abcdef"})"));
    CHECK_FALSE(stableVersion(R"({"draft":false,"prerelease":false,"tag_name":"v99.1.1.1-rc"})"));
    CHECK_FALSE(stableVersion(R"({"draft":false,"prerelease":false,"tag_name":"v99.1.1"})"));
}

TEST_CASE("Release tags use numeric version order with or without v", "[updates]") {
    auto a = stableVersion(R"({"draft":false,"prerelease":false,"tag_name":"v26.12.27.938"})");
    auto b = stableVersion(R"({"draft":false,"prerelease":false,"tag_name":"26.12.27.1000"})");
    REQUIRE(a);
    REQUIRE(b);
    Version installed{26, 12, 27, 938};
    CHECK(*a == installed);
    CHECK(*b > installed);
}
