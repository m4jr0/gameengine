// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/reflection/property.h"
#include "comet/core/reflection/property_collection.h"
#include "comet/core/reflection/reflection.h"
#include "comet/core/reflection/reflection_traits.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <type_traits>
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/tuple.h"
#include "comet/core/string/c_string.h"

namespace comet {
namespace comettests {
namespace {
struct TestObject {
  f32 speed{1.0f};
  bool is_enabled{true};
  u32 count{12};
  u32 internal_state{42};
};

struct OtherObject {
  f32 value{0.0f};
};

struct EmptyObject {};

struct AliasedObject {
  u32 id{0};
  u32 hidden{0};
};

struct InvalidObject {};

struct WrongObject {};
}  // namespace
}  // namespace comettests

namespace reflection {
template <>
struct ReflectionTraits<comettests::TestObject> {
  static constexpr auto GetProperties() {
    return GenerateProperties(
        GenerateProperty("speed", &comettests::TestObject::speed),
        GenerateProperty("is_enabled", &comettests::TestObject::is_enabled),
        GenerateProperty("count", &comettests::TestObject::count));
  }
};

template <>
struct ReflectionTraits<comettests::AliasedObject> {
  static constexpr auto GetProperties() {
    using T = comettests::AliasedObject;
    return GenerateProperties(
        GenerateProperty("id", &T::id, {.alias = "key"}),
        GenerateProperty("second", &T::id));
  }
};

template <>
struct ReflectionTraits<comettests::EmptyObject> {
  static constexpr auto GetProperties() { return GenerateProperties(); }
};

template <>
struct ReflectionTraits<comettests::InvalidObject> {
  static constexpr auto GetProperties() { return 42; }
};

template <>
struct ReflectionTraits<comettests::WrongObject> {
  static constexpr auto GetProperties() {
    return GenerateProperties(
        GenerateProperty("value", &comettests::OtherObject::value));
  }
};
}  // namespace reflection

namespace comettests {
namespace {
TEST_CASE(
    "Property predicates stop at the first rejection", "[comet][reflection]") {
  usize visits{0};
  const auto reject_second{[&](const auto&) { return ++visits != 2; }};
  CHECK(reflection::CheckAllProperties<EmptyObject>(reject_second));
  CHECK(visits == 0);
  CHECK_FALSE(reflection::CheckAllProperties<TestObject>(reject_second));
  CHECK(visits == 2);
}

// A repeated member lets us observe whether lookup stops at the first match.
static_assert(reflection::FindAuthoredName(&AliasedObject::id)[0] == 'k');
static_assert(reflection::FindAuthoredName(&AliasedObject::hidden) == nullptr);

using TestProperty = reflection::Property<TestObject, f32>;

static_assert(reflection::PropertyDescriptor<TestProperty>);
static_assert(reflection::PropertyDescriptor<const TestProperty>);
static_assert(reflection::PropertyDescriptor<TestProperty&>);
static_assert(reflection::PropertyDescriptor<const TestProperty&>);
static_assert(reflection::PropertyDescriptor<TestProperty&&>);
static_assert(reflection::PropertyDescriptor<volatile TestProperty>);

static_assert(!reflection::PropertyDescriptor<f32>);
static_assert(!reflection::PropertyDescriptor<TestObject>);
static_assert(!reflection::PropertyDescriptor<TestProperty*>);

constexpr auto speed_property{
    reflection::GenerateProperty("speed", &TestObject::speed)};

static_assert(std::is_same_v<std::remove_cvref_t<decltype(speed_property)>,
                             TestProperty>);

static_assert(std::is_same_v<TestProperty::Object, TestObject>);
static_assert(std::is_same_v<TestProperty::Value, f32>);
static_assert(speed_property.member == &TestObject::speed);

using ValidCollection = decltype(reflection::GenerateProperties(
    reflection::GenerateProperty("speed", &TestObject::speed),
    reflection::GenerateProperty("is_enabled", &TestObject::is_enabled)));

using MixedCollection = decltype(reflection::GenerateProperties(
    reflection::GenerateProperty("speed", &TestObject::speed),
    reflection::GenerateProperty("value", &OtherObject::value)));

using InvalidCollection = Tuple<f32, bool>;

using EmptyCollection = decltype(reflection::GenerateProperties());

static_assert(reflection::PropertyCollection<ValidCollection, TestObject>);

static_assert(
    reflection::PropertyCollection<const ValidCollection&, TestObject>);

static_assert(!reflection::PropertyCollection<ValidCollection, OtherObject>);
static_assert(!reflection::PropertyCollection<MixedCollection, TestObject>);
static_assert(!reflection::PropertyCollection<InvalidCollection, TestObject>);
static_assert(reflection::PropertyCollection<EmptyCollection, TestObject>);

static_assert(reflection::Reflected<TestObject>);
static_assert(reflection::Reflected<EmptyObject>);

static_assert(!reflection::Reflected<OtherObject>);
static_assert(!reflection::Reflected<InvalidObject>);
static_assert(!reflection::Reflected<WrongObject>);
static_assert(!reflection::Reflected<f32>);

static_assert(reflection::IsReflected<TestObject>());
static_assert(!reflection::IsReflected<OtherObject>());

constexpr TestObject const_object{};

static_assert(std::is_same_v<decltype(const_object.*(speed_property.member)),
                             const f32&>);

constexpr bool TestConstexprPropertyIteration() {
  TestObject object{};
  usize count{0};

  reflection::ForEachProperty<TestObject>([&](const auto& property) {
    object.*(property.member) = {};
    ++count;
  });

  return count == 3 && object.speed == 0.0f && !object.is_enabled &&
         object.count == 0 && object.internal_state == 42;
}

static_assert(TestConstexprPropertyIteration());
}  // namespace
}  // namespace comettests
}  // namespace comet

TEST_CASE("Reflection management", "[comet::reflection]") {
  SECTION("Property access.") {
    constexpr auto property{comet::reflection::GenerateProperty(
        "speed", &comet::comettests::TestObject::speed)};

    comet::comettests::TestObject first{};
    comet::comettests::TestObject second{};

    first.*(property.member) = 2.0f;
    second.*(property.member) = 3.0f;

    REQUIRE(first.speed == 2.0f);
    REQUIRE(second.speed == 3.0f);

    REQUIRE(first.internal_state == 42);
    REQUIRE(second.internal_state == 42);

    REQUIRE(comet::AreStringsEqual(property.name, "speed"));
  }

  SECTION("Property iteration.") {
    comet::comettests::TestObject object{};
    comet::usize count{0};

    comet::reflection::ForEachProperty<comet::comettests::TestObject>(
        [&](const auto& property) {
          object.*(property.member) = {};
          ++count;
        });

    REQUIRE(count == 3);
    REQUIRE(object.speed == 0.0f);
    REQUIRE(!object.is_enabled);
    REQUIRE(object.count == 0);
    REQUIRE(object.internal_state == 42);
  }

  SECTION("Property iteration order.") {
    const comet::schar* expected_names[]{"speed", "is_enabled", "count"};

    comet::usize count{0};

    comet::reflection::ForEachProperty<comet::comettests::TestObject>(
        [&](const auto& property) {
          REQUIRE(count < 3);
          REQUIRE(comet::AreStringsEqual(property.name, expected_names[count]));
          ++count;
        });

    REQUIRE(count == 3);
  }

  SECTION("Empty property collection iteration.") {
    comet::usize count{0};

    comet::reflection::ForEachProperty<comet::comettests::EmptyObject>(
        [&](const auto&) { ++count; });

    REQUIRE(count == 0);
  }
}
