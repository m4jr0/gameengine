// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/id/id128.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/memory_utils.h"
#include "comet/core/string/c_string.h"
#include "comet/core/string/hex.h"

namespace comet {
namespace comettests {
namespace {
constexpr Id128 kId{0x0123456789abcdefULL, 0x0011223344556677ULL};
constexpr schar kText[]{"01234567-89ab-cdef-0011-223344556677"};

TEST_CASE("Hex digits use the input type's full width", "[comet][hex]") {
  STATIC_REQUIRE(GetHexDigit(u8{0xab}, 0) == 'a');
  STATIC_REQUIRE(GetHexDigit(u8{0xab}, 1) == 'b');
  STATIC_REQUIRE(GetHexDigit(u8{0xab}, 2) == '\0');

  STATIC_REQUIRE(GetHexDigit(u16{0xab}, 0) == '0');
  STATIC_REQUIRE(GetHexDigit(u16{0xab}, 2) == 'a');
  STATIC_REQUIRE(GetHexDigit(u16{0xab}, 4) == '\0');

  STATIC_REQUIRE(GetHexDigit(u32{0xab}, 6) == 'a');
  STATIC_REQUIRE(GetHexDigit(u32{0xab}, 7) == 'b');
  STATIC_REQUIRE(GetHexDigit(u32{0xab}, 8) == '\0');

  STATIC_REQUIRE(GetHexDigit(u64{0xab}, 0) == '0');
  STATIC_REQUIRE(GetHexDigit(u64{0xab}, 14) == 'a');
  STATIC_REQUIRE(GetHexDigit(u64{0xab}, 15) == 'b');
  STATIC_REQUIRE(GetHexDigit(u64{0xab}, 16) == '\0');
}

template <typename T>
void CheckHexParsing() {
  T value{0};
  for (const auto* digits : {"0123456789abcdef", "0123456789ABCDEF"}) {
    for (usize i{0}; digits[i] != '\0'; ++i) {
      REQUIRE(TryParseHexDigit(digits[i], value));
      CHECK(value == i);
    }
  }

  value = 42;
  CHECK_FALSE(TryParseHexDigit('g', value));
  CHECK(value == 42);
  CHECK_FALSE(TryParseHexDigit('\0', value));
  CHECK(value == 42);
}

TEST_CASE("Hex parsing accepts unsigned output widths", "[comet][hex]") {
  CheckHexParsing<u8>();
  CheckHexParsing<u16>();
  CheckHexParsing<u32>();
  CheckHexParsing<u64>();
}

TEST_CASE("Addresses always use 16 hex digits", "[comet][hex]") {
  schar address[memory::kHexAddressBufferLen]{};
  memory::ConvertAddressToHex(uptr{0xabc}, address, sizeof(address));
  CHECK(AreStringsEqual(address, "0x0000000000000abc"));
}

TEST_CASE("128-bit IDs round-trip in canonical spelling", "[comet][id128]") {
  static_assert(sizeof(Id128) == 16);
  static_assert(GenerateHash(kId) == HashCombine(kId.high, kId.low));
  constexpr schar kMixedCase[]{"01234567-89Ab-CDEF-0011-223344556677"};
  Id128 parsed{};
  REQUIRE(TryParseId128(kMixedCase, sizeof(kMixedCase) - 1, parsed));
  CHECK(parsed == kId);

  schar buffer[kId128BufferLength]{};
  REQUIRE(
      BufferFormatter<Id128>::Format(parsed, buffer, sizeof(buffer)) ==
      kId128StringLength);
  CHECK(AreStringsEqual(buffer, kText));

  for (const auto id : {Id128{}, kId, Id128{kU64Max, kU64Max}}) {
    REQUIRE(FormatId128(id, buffer, sizeof(buffer)) == kId128StringLength);
    buffer[kId128StringLength] = '!';
    REQUIRE(TryParseId128(buffer, kId128StringLength, parsed));
    CHECK(parsed == id);
  }
}

TEST_CASE(
    "128-bit ID formatting respects buffer boundaries", "[comet][id128]") {
  CHECK(FormatId128(kId, nullptr, kId128BufferLength) == 0);
  for (usize capacity{0}; capacity <= kId128BufferLength; ++capacity) {
    schar buffer[kId128BufferLength + 1]{};
    buffer[capacity] = '!';
    const auto written{FormatId128(kId, buffer, capacity)};
    CHECK(buffer[capacity] == '!');
    CHECK(written == (capacity ? capacity - 1 : 0));
    if (capacity) {
      CHECK(buffer[written] == '\0');
      CHECK(Compare(buffer, written, kText, written) == 0);
    }
  }
}

TEST_CASE(
    "Malformed 128-bit IDs leave the destination intact", "[comet][id128]") {
  Id128 parsed{kId};
  CHECK_FALSE(TryParseId128(nullptr, kId128StringLength, parsed));
  CHECK_FALSE(TryParseId128(kText, kId128StringLength - 1, parsed));
  CHECK_FALSE(TryParseId128(kText, kId128StringLength + 1, parsed));
  CHECK(parsed == kId);

  schar text[]{"fedcba98-7654-3210-fedc-ba9876543210"};
  for (usize i{0}; i < kId128StringLength; ++i) {
    const auto original{text[i]};
    text[i] = original == '-' ? '0' : 'g';
    CHECK_FALSE(TryParseId128(text, kId128StringLength, parsed));
    CHECK(parsed == kId);
    text[i] = '\0';
    CHECK_FALSE(TryParseId128(text, kId128StringLength, parsed));
    CHECK(parsed == kId);
    text[i] = original;
  }
}
}  // namespace
}  // namespace comettests
}  // namespace comet
