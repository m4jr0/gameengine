// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "generated.h"

int main() {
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
  return T{}.value0 ? 1 : 0;
}
