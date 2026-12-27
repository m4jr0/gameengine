// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/string/c_string.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

TEST_CASE("Core formatting writes caller-owned buffers", "[comet][string]") {
  comet::schar buffer[32]{};

  const auto required{
      comet::FormatToBuffer(buffer, sizeof(buffer), "%s %d", "asset", 42)};

  REQUIRE(required == 8);
  REQUIRE(comet::AreStringsEqual(buffer, "asset 42"));
}

TEST_CASE("Core formatting reports truncation", "[comet][string]") {
  comet::schar buffer[5]{};

  const auto required{
      comet::FormatToBuffer(buffer, sizeof(buffer), "%s", "abcdef")};

  REQUIRE(required == 6);
  REQUIRE(comet::AreStringsEqual(buffer, "abcd"));
}

TEST_CASE("Core formatting rejects invalid buffers", "[comet][string]") {
  comet::schar buffer[4]{};

  REQUIRE(comet::FormatToBuffer(buffer, 0, "%s", "abc") < 0);
  REQUIRE(comet::FormatToBuffer(nullptr, 4, "%s", "abc") < 0);
  REQUIRE(comet::FormatToBuffer(buffer, sizeof(buffer), nullptr) < 0);
}

TEST_CASE("Explicit string lengths delimit the full comparison",
          "[comet][string]") {
  using namespace comet;
  const auto check{[]<typename Char>(const Char* lhs, const Char* rhs) {
    const Char* empty{nullptr};
    CHECK(Compare(empty, 0, empty, 0) == 0);
    CHECK(Compare(empty, 0, lhs, 0) == 0);
    CHECK(AreStringsEqual(empty, 0, lhs, 0));
    CHECK(Compare(empty, 0, lhs, 1) < 0);
    CHECK(Compare(lhs, 1, empty, 0) > 0);
    CHECK(Compare(lhs, 2, rhs, 2) == 0);
    CHECK(Compare(lhs, 1, rhs, 2) < 0);
    CHECK(Compare(lhs, 2, rhs, 1) > 0);
    CHECK(Compare(lhs, 3, rhs, 3) < 0);
    CHECK(Compare(rhs, 3, lhs, 3) > 0);
    CHECK_FALSE(AreStringsEqual(lhs, 3, rhs, 3));
    CHECK(Compare(lhs, rhs) == 0);
  }};

  constexpr schar kFirst[]{'a', '\0', 'b'};
  constexpr schar kSecond[]{'a', '\0', 'c'};
  check(kFirst, kSecond);
  constexpr wchar kWideFirst[]{L'a', L'\0', L'b'};
  constexpr wchar kWideSecond[]{L'a', L'\0', L'c'};
  check(kWideFirst, kWideSecond);

  constexpr schar kPrefix[]{'a', 'b'};
  CHECK(Compare(kPrefix, 2, "ab", 2) == 0);
  CHECK(Compare(kPrefix, 2, "abc", 3) < 0);
  CHECK(Compare(L"\u0100", 1, L"\u00ff", 1) > 0);
}
