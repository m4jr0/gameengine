// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/optional.h"
#include "comet/core/result.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <utility>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace comettests {
namespace {
enum class ReadError : u8 { Missing, Invalid };

struct MoveOnly {
  explicit MoveOnly(s32 value) : value{value} {}
  MoveOnly(MoveOnly&&) noexcept = default;
  MoveOnly& operator=(MoveOnly&&) noexcept = default;

  s32 value{0};
};

struct Counted {
  explicit Counted(u32& live) : live{live} { ++live; }
  Counted(const Counted&) = delete;
  ~Counted() { --live; }

  u32& live;
};

TEST_CASE(
    "Optional distinguishes an absent value from false", "[comet][optional]") {
  constexpr Optional<bool> absent{};
  STATIC_REQUIRE_FALSE(absent.HasValue());
  STATIC_REQUIRE(absent.GetValueOr(true));
  STATIC_REQUIRE(absent.TryGet() == nullptr);

  constexpr Optional<bool> disabled{false};
  STATIC_REQUIRE(disabled.HasValue());
  STATIC_REQUIRE_FALSE(disabled.GetValue());
  STATIC_REQUIRE_FALSE(disabled.GetValueOr(true));
  STATIC_REQUIRE_FALSE(*disabled.TryGet());
}

TEST_CASE(
    "Optional owns one in-place value until reset or destruction",
    "[comet][optional]") {
  u32 live{0};
  {
    Optional<Counted> slot{};
    slot.Emplace(live);
    CHECK(live == 1);
    slot.Emplace(live);
    CHECK(live == 1);
    CHECK(slot.TryGet() == &slot.GetValue());
    slot.Reset();
    CHECK(live == 0);
    CHECK_FALSE(slot.HasValue());
    slot.Emplace(live);
  }
  CHECK(live == 0);

  STATIC_REQUIRE_FALSE(is_constructible_v<Optional<MoveOnly>, const MoveOnly&>);
  Optional<MoveOnly> value{};
  value.Emplace(7);
  const auto moved{std::move(value).GetValueOr(MoveOnly{42})};
  CHECK(moved.value == 7);
  CHECK(value.HasValue());
  value.Reset();
  CHECK(std::move(value).GetValueOr(MoveOnly{42}).value == 42);
}

TEST_CASE(
    "Result distinguishes equal payload types and switches outcomes",
    "[comet][result]") {
  using Lookup = Result<u32, u32>;
  STATIC_REQUIRE_FALSE(is_default_constructible_v<Lookup>);
  constexpr auto found{Lookup::Ok(0u)};
  constexpr auto missing{Lookup::Err(0u)};
  STATIC_REQUIRE(found.HasValue());
  STATIC_REQUIRE(found.GetValue() == 0);
  STATIC_REQUIRE(missing.HasError());
  STATIC_REQUIRE(missing.GetError() == 0);

  auto result{found};
  result = missing;
  REQUIRE_FALSE(result);
  result.GetError() = 3;
  CHECK(result.GetError() == 3);
  result = Lookup::Ok(2u);
  REQUIRE(result);
  CHECK(result.GetValue() == 2);
}

TEST_CASE(
    "Result supports void success and constructs only the active payload",
    "[comet][result]") {
  using Status = Result<void, ReadError>;
  STATIC_REQUIRE(Status::Ok().HasValue());
  STATIC_REQUIRE(
      Status::Err(ReadError::Missing).GetError() == ReadError::Missing);

  u32 live{0};
  {
    const auto failure{Result<Counted, ReadError>::Err(ReadError::Invalid)};
    REQUIRE(failure.HasError());
    CHECK(live == 0);
    const auto success{Result<Counted, ReadError>::Ok(live)};
    REQUIRE(success.HasValue());
    CHECK(live == 1);
  }
  CHECK(live == 0);
}

TEST_CASE("Result supports move-only values and errors", "[comet][result]") {
  using Lookup = Result<MoveOnly, MoveOnly>;
  STATIC_REQUIRE_FALSE(is_copy_constructible_v<Lookup>);
  auto result{Lookup::Ok(5)};
  const auto value{std::move(result).GetValue()};
  CHECK(value.value == 5);
  result = Lookup::Err(8);
  const auto error{std::move(result).GetError()};
  CHECK(error.value == 8);
}
}  // namespace
}  // namespace comettests
}  // namespace comet
