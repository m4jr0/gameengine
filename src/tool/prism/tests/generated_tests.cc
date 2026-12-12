// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <catch2/catch_test_macros.hpp>
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "generated.generated.h"
#include "generated.generated.h"

TEST_CASE("Prism generated types match Comet", "[prism][generated]") {
  using T = prism_test::generated::All;
  static_assert(std::is_same_v<decltype(T::value0), bool>);
  static_assert(std::is_same_v<decltype(T::value1), comet::s8>);
  static_assert(std::is_same_v<decltype(T::value2), comet::s16>);
  static_assert(std::is_same_v<decltype(T::value3), comet::s32>);
  static_assert(std::is_same_v<decltype(T::value4), comet::s64>);
  static_assert(std::is_same_v<decltype(T::value5), comet::u8>);
  static_assert(std::is_same_v<decltype(T::value6), comet::u16>);
  static_assert(std::is_same_v<decltype(T::value7), comet::u32>);
  static_assert(std::is_same_v<decltype(T::value8), comet::u64>);
  static_assert(std::is_same_v<decltype(T::value9), comet::f32>);
  static_assert(std::is_same_v<decltype(T::value10), comet::f64>);
  static_assert(std::is_trivially_copyable_v<T>);
  CHECK_FALSE(T{}.value0);
}
