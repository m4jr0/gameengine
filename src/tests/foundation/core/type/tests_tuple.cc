// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/container/tuple.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <functional>
#include <utility>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace comettests {
namespace {
static_assert(!is_default_constructible_v<Tuple<u32&>>);

constexpr Tuple empty{};
static_assert(empty.GetSize() == 0);
static_assert(empty.Apply([] { return true; }));

constexpr Tuple repeated{u32{2}, u32{5}, false};
static_assert(repeated.GetSize() == 3);
static_assert(repeated.Get<1>() == 5);
static_assert(is_same_v<decltype(repeated.Get<0>()), const u32&>);
static_assert(repeated.Apply([](u32 a, u32 b, bool flip) {
  return flip ? b - a : a + b;
}) == 7);

TEST_CASE(
    "Tuple preserves the lifetime and category of its elements",
    "[comet][tuple]") {
  struct Owner {
    explicit Owner(u32 id) : id{id} {}
    Owner(Owner&&) = default;
    Owner(const Owner&) = delete;
    u32 id{0};
  };

  Tuple values{Owner{42}, u32{0}};
  values.Get<1>() = 3;
  const auto sum{std::move(values).Apply(
      [](Owner owner, u32 offset) { return owner.id + offset; })};
  CHECK(sum == 45);

  u32 count{0};
  Tuple<u32&> arguments{std::ref(count)};
  std::move(arguments).Apply([](u32& value) { ++value; });
  CHECK(count == 1);
}
}  // namespace
}  // namespace comettests
}  // namespace comet
