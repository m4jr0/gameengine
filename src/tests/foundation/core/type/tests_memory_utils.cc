// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/memory/memory_utils.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

TEST_CASE("CompareMemory compares unsigned bytes", "[comet][memory]") {
  using comet::memory::CompareMemory;
  constexpr comet::u8 lhs[]{0x00, 0x7f, 0x80, 0xff};
  constexpr comet::u8 rhs[]{0x00, 0x7f, 0xff, 0x00};
  constexpr comet::u8 same[]{0x00, 0x7f, 0x80, 0xff};

  CHECK(CompareMemory(lhs, same, sizeof(lhs)) == 0);
  CHECK(CompareMemory(lhs, rhs, 2) == 0);
  CHECK(CompareMemory(lhs, rhs, sizeof(lhs)) < 0);
  CHECK(CompareMemory(rhs, lhs, sizeof(lhs)) > 0);
  CHECK(CompareMemory(lhs + 1, same + 1, sizeof(lhs) - 1) == 0);
  CHECK(CompareMemory(lhs + 1, lhs + 2, 1) < 0);
}

TEST_CASE("CompareMemory accepts empty ranges", "[comet][memory]") {
  using comet::memory::CompareMemory;
  constexpr comet::u8 data[]{0xff};

  CHECK(CompareMemory(nullptr, nullptr, 0) == 0);
  CHECK(CompareMemory(data, nullptr, 0) == 0);
  CHECK(CompareMemory(nullptr, data, 0) == 0);
}
