// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/memory/allocator/default_allocator.h"
#include "comet/core/memory/memory_utils.h"
#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/container_serialization.h"
#include "comet/core/serialization/fixed_serialization.h"
#include "comet/core/serialization/math_serialization.h"
#include "comet/core/serialization/serialization.h"
#include "comet/core/serialization/string_serialization.h"
#include "comet/core/string/fixed_text.h"
#include "comet/data/asset/asset_ref.h"
#include "comet/data/resource/resource_id_serialization.h"
#include "generation_fixture.h"
#include "generic_fixture.h"
#include "prism/schema/value.h"
#include "value_fixture.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
#include <fstream>
#include <iterator>
#include <limits>
#include <string_view>
#include <type_traits>

#include "catch2/catch_message.hpp"
#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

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

TEST_CASE("Prism generated defaults preserve values", "[prism][generated]") {
  constexpr prism_test::generated::Defaults defaults{};

  static_assert(defaults.enabled);
  static_assert(defaults.small == -128);
  static_assert(defaults.low == std::numeric_limits<comet::s64>::min());
  static_assert(defaults.high == 18446744073709551615ULL);
  static_assert(defaults.count == 12);
  static_assert(defaults.speed == 1.0f);
  static_assert(defaults.offset == -0.025);
  CHECK(defaults.enabled);
}

TEST_CASE("Prism initializes nested declared types", "[prism][generated]") {
  constexpr prism_test::generated::Container container{};

  static_assert(container.nested.count == 42);
  static_assert(std::is_trivially_copyable_v<decltype(container)>);

  CHECK(container.nested.count == 42);
}

TEST_CASE("Prism preserves native constructor defaults", "[prism][generated]") {
  const prism_test::generated::NativeDefaults defaults{};
  CHECK(defaults.local == comet::math::Mat4{1.0f});
  CHECK((defaults.position == comet::math::Vec3{1.0f, 2.0f, 3.0f}));
  CHECK((defaults.rotation == comet::math::Quat{1.0f, 0.0f, 0.0f, 0.0f}));
}

TEST_CASE("Prism generates native Comet arrays", "[prism][generated]") {
  using T = prism_test::generated::GenericFixture;
  using Item = prism_test::generic::Item;

  static_assert(std::is_same_v<decltype(T::ids), comet::Array<comet::u32>>);
  static_assert(std::is_same_v<decltype(T::items), comet::Array<Item>>);
  static_assert(
      std::is_same_v<decltype(T::nested), comet::Array<comet::Array<Item>>>);
  static_assert(
      std::is_same_v<decltype(T::positions), comet::Array<comet::math::Vec3>>);

  const T value{};
  CHECK(value.ids.IsEmpty());
  CHECK(value.items.IsEmpty());
  CHECK(value.nested.IsEmpty());
  CHECK(value.positions.IsEmpty());
  CHECK(value.ids.GetAllocator() == nullptr);
}

TEST_CASE("Prism generates native Comet containers", "[prism][generated]") {
  using T = prism_test::generated::NativeContainers;
  using Item = prism_test::generic::Item;

  static_assert(std::is_same_v<decltype(T::items),
                               comet::Map<comet::u32, comet::Array<Item>>>);
  static_assert(
      std::is_same_v<decltype(T::pair), comet::Pair<comet::u32, comet::f32>>);
  static_assert(
      std::is_same_v<decltype(T::identifiers), comet::HashSet<comet::u32>>);
  static_assert(
      std::is_same_v<decltype(T::ordered), comet::OrderedSet<comet::u32>>);
  static_assert(std::is_same_v<decltype(T::queue), comet::RingQueue<Item>>);
  static_assert(std::is_same_v<decltype(T::flags), comet::Bitset>);

  const T value{};
  CHECK(value.items.IsEmpty());
  CHECK(value.identifiers.IsEmpty());
  CHECK(value.ordered.IsEmpty());
  CHECK(value.queue.IsEmpty());
  CHECK(value.flags.GetSize() == 0);
}

TEST_CASE(
    "Prism counts entries, queued elements and bits", "[prism][generated]") {
  using namespace comet;
  auto* allocator{&memory::GetDefaultAllocator()};
  prism_test::generated::SizedContainers value{
      .items = Map<u32, u32>{allocator},
      .identifiers = HashSet<u32>{allocator},
      .ordered = OrderedSet<u32>{allocator},
      .queue = RingQueue<u32>{allocator, 8},
      .flags = Bitset::WithSize(allocator, 1),
  };
  value.items.Set(u32{1}, u32{42});
  value.identifiers.Add(u32{1});
  value.ordered.Add(u32{1});
  value.queue.Push(u32{1});
  REQUIRE(ValidatePrism(value));

  SECTION("map entries") { value.items.Set(u32{2}, u32{42}); }
  SECTION("hash set entries") { value.identifiers.Add(u32{2}); }
  SECTION("ordered set elements") { value.ordered.Add(u32{2}); }
  SECTION("occupied queue slots") { value.queue.Push(u32{2}); }
  SECTION("bit count, even when all bits are clear") {
    value.flags = Bitset::WithSize(allocator, 2);
  }

  CHECK_FALSE(ValidatePrism(value));
}

TEST_CASE("Prism generates fixed-size Comet arrays", "[prism][generated]") {
  using T = prism_test::generated::FixedContainers;
  using Item = prism_test::generic::Item;

  static_assert(
      std::is_same_v<decltype(T::indices), comet::StaticArray<comet::u32, 3>>);
  static_assert(
      std::is_same_v<decltype(T::matrix),
                     comet::StaticArray<comet::StaticArray<comet::f32, 4>, 4>>);
  static_assert(std::is_same_v<decltype(T::items),
                               comet::Array<comet::StaticArray<Item, 2>>>);
  static_assert(
      std::is_same_v<decltype(T::empty), comet::StaticArray<comet::u32, 0>>);

  const T value{};
  CHECK(value.indices.GetSize() == 3);
  CHECK(value.matrix.GetSize() == 4);
  CHECK(value.items.IsEmpty());
  CHECK(value.empty.GetSize() == 0);
}

TEST_CASE("Prism generates Comet reflection traits", "[prism][generated]") {
  using T = prism_test::generated::FixedContainers;
  static_assert(comet::reflection::Reflected<T>);

  constexpr auto properties{
      comet::reflection::ReflectionTraits<T>::GetProperties()};

  static_assert(properties.GetSize() == 4);
  static_assert(properties.Get<0>().member == &T::indices);
  static_assert(properties.Get<1>().member == &T::matrix);
  static_assert(properties.Get<2>().member == &T::items);
  static_assert(properties.Get<3>().member == &T::empty);

  CHECK(std::string_view{properties.Get<0>().name} == "indices");
}

TEST_CASE("Prism serializes nested reflected properties",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  prism_test::generated::Container input{};
  input.nested.count = 0x12345678;
  usize size{0};
  REQUIRE(GetSerializedSize(input, size));
  REQUIRE(size == 4);

  u8 bytes[4]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, input));
  CHECK(bytes[0] == 0x78);
  CHECK(bytes[1] == 0x56);
  CHECK(bytes[2] == 0x34);
  CHECK(bytes[3] == 0x12);

  prism_test::generated::Container output{};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, output));
  CHECK(output.nested.count == input.nested.count);
  CHECK(reader.GetRemainingSize() == 0);

  BinaryReader truncated{bytes, 3};
  output.nested.count = 42;
  CHECK_FALSE(Deserialize(truncated, output));
  CHECK(truncated.GetError() == ArchiveError::OutOfBounds);
  CHECK(output.nested.count == 42);
}

TEST_CASE("Binary archives encode scalars and reject invalid input",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  u8 bytes[7]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, true));
  REQUIRE(Serialize(writer, s16{-2}));
  REQUIRE(Serialize(writer, f32{1.0f}));
  CHECK(bytes[0] == 1);
  CHECK(bytes[1] == 0xfe);
  CHECK(bytes[2] == 0xff);
  CHECK(bytes[3] == 0);
  CHECK(bytes[4] == 0);
  CHECK(bytes[5] == 0x80);
  CHECK(bytes[6] == 0x3f);
  CHECK_FALSE(Serialize(writer, u8{1}));
  CHECK(writer.GetError() == ArchiveError::OutOfBounds);

  BinaryReader reader{bytes, sizeof(bytes)};
  bool flag{false};
  s16 integer{0};
  f32 real{0};
  REQUIRE(Deserialize(reader, flag));
  REQUIRE(Deserialize(reader, integer));
  REQUIRE(Deserialize(reader, real));
  CHECK(flag);
  CHECK(integer == -2);
  CHECK(real == 1.0f);

  bytes[0] = 2;
  BinaryReader invalid{bytes, sizeof(bytes)};
  CHECK_FALSE(Deserialize(invalid, flag));
  CHECK(invalid.GetError() == ArchiveError::InvalidValue);
  CHECK(flag);

  SizeArchive size{};
  REQUIRE(size.WriteBytes(nullptr, kUSizeMax));
  CHECK_FALSE(size.WriteBytes(nullptr, 1));
  CHECK(size.GetError() == ArchiveError::Overflow);
}

TEST_CASE("Prism serializes all primitive properties",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  const prism_test::generated::All input{true, -1, -2,      -3,    kS64Min, 5,
                                         6,    7,  kU64Max, 1.25f, -2.5};

  usize size{0};
  REQUIRE(GetSerializedSize(input, size));
  REQUIRE(size == 43);

  u8 bytes[43]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, input));
  CHECK(writer.GetOffset() == size);

  prism_test::generated::All output{};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, output));

  reflection::ForEachProperty<prism_test::generated::All>(
      [&](const auto& property) {
        CHECK(output.*property.member == input.*property.member);
      });

  CHECK(reader.GetRemainingSize() == 0);
}

TEST_CASE("Prism serializes native math properties", "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  prism_test::generated::NativeDefaults input{};
  input.local[2][1] = 7.0f;
  input.rotation = math::Quat{4.0f, 1.0f, 2.0f, 3.0f};
  usize size{0};
  REQUIRE(GetSerializedSize(input, size));
  REQUIRE(size == 92);

  u8 bytes[92]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, input));
  CHECK(writer.GetOffset() == size);
  // Check a non-diagonal matrix component and quaternion x/w ordering.
  CHECK(bytes[38] == 0xe0);
  CHECK(bytes[39] == 0x40);
  CHECK(bytes[78] == 0x80);
  CHECK(bytes[79] == 0x3f);
  CHECK(bytes[90] == 0x80);
  CHECK(bytes[91] == 0x40);

  prism_test::generated::NativeDefaults output{};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, output));
  CHECK(output.local == input.local);
  CHECK(output.position == input.position);
  CHECK(output.rotation == input.rotation);
  CHECK(reader.GetRemainingSize() == 0);

  math::Vec3 vector{9.0f};
  BinaryReader truncated{bytes, 8};
  CHECK_FALSE(Deserialize(truncated, vector));
  CHECK(vector == math::Vec3{9.0f});
}

namespace comet {
namespace serialization {
namespace {
enum class CustomMode : u16 {};
}  // namespace

template <>
struct SerializationTraits<CustomMode> {
  static bool Read(BinaryReader& reader, CustomMode& value) {
    u16 encoded{0};
    if (!Deserialize(reader, encoded)) return false;
    value = static_cast<CustomMode>(encoded);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

TEST_CASE("Binary serialization encodes enum underlying values",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  enum class Mode : u16 { Active = 0x1234 };

  u8 bytes[2]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, Mode::Active));
  CHECK(bytes[0] == 0x34);
  CHECK(bytes[1] == 0x12);

  Mode output{};
  BinaryReader reader{bytes, sizeof(bytes), nullptr, 0, 0, 0};
  REQUIRE(Deserialize(reader, output));
  CHECK(output == Mode::Active);

  STATIC_REQUIRE(HasCustomReader<CustomMode>);
  STATIC_REQUIRE_FALSE(HasCustomWriter<BinaryWriter, CustomMode>);
  CustomMode custom{};
  BinaryReader limited{bytes, sizeof(bytes), nullptr, 0, 0, 0};
  CHECK_FALSE(Deserialize(limited, custom));
  CHECK(limited.GetError() == ArchiveError::LimitExceeded);
  CHECK(limited.GetOffset() == 0);

  BinaryReader allowed{bytes, sizeof(bytes), nullptr, 0, 0, 1};
  REQUIRE(Deserialize(allowed, custom));
  CHECK(static_cast<u16>(custom) == 0x1234);
}

TEST_CASE("Prism serializes fixed containers", "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  prism_test::generated::FixedSerializationFixture input{};
  input.indices[0] = 0x12345678;
  input.indices[1] = 2;
  input.indices[2] = 3;
  input.matrix[1][0] = 7.0f;
  input.pair.key = 9;
  input.pair.value = 2.5f;
  usize size{0};
  REQUIRE(GetSerializedSize(input, size));
  REQUIRE(size == 36);

  u8 bytes[36]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, input));
  CHECK(bytes[0] == 0x78);
  CHECK(bytes[1] == 0x56);
  CHECK(bytes[2] == 0x34);
  CHECK(bytes[3] == 0x12);
  CHECK(bytes[22] == 0xe0);
  CHECK(bytes[23] == 0x40);
  CHECK(bytes[28] == 9);
  CHECK(writer.GetOffset() == size);

  prism_test::generated::FixedSerializationFixture output{};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, output));
  CHECK(output.indices == input.indices);
  CHECK(output.matrix == input.matrix);
  CHECK(output.pair.key == input.pair.key);
  CHECK(output.pair.value == input.pair.value);
  CHECK(reader.GetRemainingSize() == 0);

  StaticArray<u32, 0> empty{};
  BinaryWriter empty_writer{nullptr, 0};
  BinaryReader empty_reader{nullptr, 0};
  CHECK(Serialize(empty_writer, empty));
  CHECK(Deserialize(empty_reader, empty));
  CHECK(empty_writer.GetOffset() == 0);

  BinaryReader truncated{bytes, 3};
  CHECK_FALSE(Deserialize(truncated, output));
  CHECK(truncated.GetError() == ArchiveError::OutOfBounds);
}

TEST_CASE("Binary serialization preserves typed resource IDs",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  struct TestTag {};

  using Id = resource::ResourceIdT<TestTag>;
  const Id input{resource::RawResourceId{0x1234}};

  usize size{0};
  REQUIRE(GetSerializedSize(input, size));
  REQUIRE(size == sizeof(resource::RawResourceId));

  u8 bytes[sizeof(resource::RawResourceId)]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, input));
  CHECK(bytes[0] == 0x34);
  CHECK(bytes[1] == 0x12);

  Id output{};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, output));
  CHECK(output == input);

  BinaryWriter invalid_writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(invalid_writer, Id::Invalid()));

  BinaryReader invalid_reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(invalid_reader, output));
  CHECK(output.IsInvalid());

  output = input;
  BinaryReader truncated{bytes, sizeof(bytes) - 1};
  CHECK_FALSE(Deserialize(truncated, output));
  CHECK(output == input);
}

TEST_CASE("Prism serializes dynamic nested arrays", "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  prism_test::generated::GenericFixture input{};
  input.ids = Array<u32>{allocator};
  input.ids.PushLast(u32{42});
  input.nested = Array<Array<prism_test::generic::Item>>{allocator};
  input.nested.EmplaceLast(allocator).EmplaceLast();
  usize size{0};
  REQUIRE(GetSerializedSize(input, size));

  auto bytes{Array<u8>::WithCapacity(allocator, size)};
  bytes.Resize(size);
  BinaryWriter writer{bytes.GetData(), size};
  REQUIRE(Serialize(writer, input));
  CHECK(bytes[0] == 1);
  CHECK(bytes[8] == 42);

  prism_test::generated::GenericFixture output{};
  BinaryReader reader{bytes.GetData(), size, allocator, 4096, 32};
  REQUIRE(Deserialize(reader, output));
  CHECK(output.ids[0] == 42);
  REQUIRE(output.nested.GetSize() == 1);
  CHECK(output.nested[0].GetSize() == 1);
  CHECK(output.nested.GetAllocator() == allocator);
  CHECK(output.nested[0].GetAllocator() == allocator);
  CHECK(reader.GetRemainingSize() == 0);

  BinaryReader limited{bytes.GetData(), size, allocator, 4096, 0};
  CHECK_FALSE(Deserialize(limited, output));
  CHECK(limited.GetError() == ArchiveError::LimitExceeded);
  CHECK(output.ids[0] == 42);

  BinaryReader missing{bytes.GetData(), size};
  CHECK_FALSE(Deserialize(missing, output));
  CHECK(missing.GetError() == ArchiveError::MissingAllocator);

  BinaryReader truncated{bytes.GetData(), 9, allocator, 4096, 32};
  CHECK_FALSE(Deserialize(truncated, output));
  CHECK(truncated.GetError() == ArchiveError::OutOfBounds);
  CHECK(output.ids[0] == 42);
}

TEST_CASE("Native text counts Unicode scalars and UTF-8 bytes together",
          "[prism][serialization]") {
  using namespace comet;
  const TString text{COMET_TCHAR("a\u00e9\U0001f600")};
  const auto metrics{text.MeasureText()};
  REQUIRE(metrics.IsValid());
  CHECK(metrics.length == 3);
  CHECK(metrics.bytes == 7);

  // UTF-16 stores the last code point as a surrogate pair.
  const char16_t wide[]{u'a', 0xe9, 0xd83d, 0xde00};
  const auto pair{unicode::MeasureText(wide, 4)};
  REQUIRE(pair.IsValid());
  CHECK(pair.length == metrics.length);
  CHECK(pair.bytes == metrics.bytes);
  CHECK_FALSE(unicode::MeasureText(wide, 3).IsValid());

  FixedText<2> fixed{};
  REQUIRE(fixed.Assign("\xc3\xa9", 2));
  CHECK(fixed.MeasureText().length == 1);
  CHECK(fixed.MeasureText().bytes == 2);
  fixed.length = 3;
  CHECK_FALSE(fixed.MeasureText().IsValid());

  const auto empty{TString{}.MeasureText()};
  CHECK(empty.length == 0);
  CHECK(empty.bytes == 0);
  CHECK_FALSE(unicode::MeasureText("\xc0\x80", 2).IsValid());
}

TEST_CASE("Strings use validated UTF-8 on the wire", "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  const u8 bytes[]{6, 0, 0, 0, 0, 0, 0, 0, 0x41, 0xc3, 0xa9, 0xe6, 0x97, 0xa5};
  TString value{};
  BinaryReader reader{bytes, sizeof(bytes), nullptr, 128, 32};
  REQUIRE(Deserialize(reader, value));
  CHECK(reader.GetRemainingSize() == 0);

  usize size{0};
  REQUIRE(GetSerializedSize(value, size));
  REQUIRE(size == sizeof(bytes));

  u8 output[sizeof(bytes)]{};
  BinaryWriter writer{output, sizeof(output)};
  REQUIRE(Serialize(writer, value));
  CHECK(comet::memory::CompareMemory(bytes, output, size) == 0);

  const u8 invalid[]{2, 0, 0, 0, 0, 0, 0, 0, 0xc0, 0x80};
  BinaryReader malformed{invalid, sizeof(invalid), nullptr, 128, 32};
  CHECK_FALSE(Deserialize(malformed, value));
  CHECK(malformed.GetError() == ArchiveError::InvalidValue);

  BinaryReader limited{bytes, sizeof(bytes)};
  CHECK_FALSE(Deserialize(limited, value));
  CHECK(limited.GetError() == ArchiveError::LimitExceeded);

  BinaryReader truncated{bytes, sizeof(bytes) - 1};
  CHECK_FALSE(Deserialize(truncated, value));
  CHECK(truncated.GetError() == ArchiveError::OutOfBounds);

  BinaryWriter again{output, sizeof(output)};
  REQUIRE(Serialize(again, value));
  CHECK(comet::memory::CompareMemory(bytes, output, size) == 0);
}

TEST_CASE("Remaining containers serialize logical contents",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  u8 bytes[256]{};

  auto round_trip = [&](const auto& input, auto& output) {
    usize size{0};
    REQUIRE(GetSerializedSize(input, size));
    REQUIRE(size <= sizeof(bytes));

    BinaryWriter writer{bytes, size};
    REQUIRE(Serialize(writer, input));
    REQUIRE(writer.GetOffset() == size);

    BinaryReader reader{bytes, size, allocator, 8192, 128};
    REQUIRE(Deserialize(reader, output));
    CHECK(reader.GetRemainingSize() == 0);

    BinaryReader truncated{bytes, size - 1, allocator, 8192, 128};
    CHECK_FALSE(Deserialize(truncated, output));

    BinaryReader limited{bytes, size, allocator, 0, 0};
    CHECK_FALSE(Deserialize(limited, output));
  };

  Map<u32, u32> map{allocator}, map_output{};
  map.Set(u32{7}, u32{42});
  map.Set(u32{3}, u32{9});
  round_trip(map, map_output);
  CHECK(map_output.GetEntryCount() == 2);
  CHECK(map_output.Get(7) == 42);
  CHECK(map_output.Get(3) == 9);

  HashSet<u32> set{allocator}, set_output{};
  set.Add(u32{7});
  set.Add(u32{3});
  round_trip(set, set_output);
  CHECK(set_output == set);

  OrderedSet<u32> ordered{allocator}, ordered_output{};
  ordered.Add(u32{7});
  ordered.Add(u32{3});
  round_trip(ordered, ordered_output);
  REQUIRE(ordered_output.GetSize() == 2);
  CHECK(ordered_output[0] == 7);
  CHECK(ordered_output[1] == 3);
  CHECK(ordered_output.IsContained(3));

  RingQueue<u32> queue{allocator, 3}, queue_output{};
  queue.Push(u32{1});
  queue.Push(u32{2});
  queue.Push(u32{3});
  queue.TryPop();
  queue.TryPop();
  queue.Push(u32{4});
  round_trip(queue, queue_output);
  CHECK(queue_output.GetCapacity() == 3);
  REQUIRE(queue_output.GetSize() == 2);
  CHECK(queue_output.Get(0) == 3);
  CHECK(queue_output.Get(1) == 4);

  auto bits{Bitset::WithSize(allocator, 10)};
  bits.Set(0);
  bits.Set(9);
  Bitset bits_output{};
  round_trip(bits, bits_output);
  CHECK(bytes[8] == 1);
  CHECK(bytes[9] == 2);
  REQUIRE(bits_output.GetSize() == 10);
  CHECK(bits_output.Test(0));
  CHECK(bits_output.Test(9));
  CHECK_FALSE(bits_output.Test(1));

  bytes[9] = 0x82;
  BinaryReader padding{bytes, 10, allocator, 8192, 128};
  CHECK_FALSE(Deserialize(padding, bits_output));
  CHECK(padding.GetError() == ArchiveError::InvalidValue);

  const u8 duplicate[]{2, 0, 0, 0, 0, 0, 0, 0, 7, 0, 0, 0, 7, 0, 0, 0};
  BinaryReader duplicate_reader{duplicate, sizeof(duplicate), allocator, 8192,
                                128};
  CHECK_FALSE(Deserialize(duplicate_reader, set_output));
  CHECK(duplicate_reader.GetError() == ArchiveError::InvalidValue);
  CHECK(set_output == set);
}

TEST_CASE("Serialized counts reject the invalid-size sentinel",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  u8 bytes[sizeof(u64)]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, static_cast<u64>(kInvalidSize)));

  auto check = [&](auto& value) {
    BinaryReader reader{bytes, sizeof(bytes), allocator, kUSizeMax, kUSizeMax};
    CHECK_FALSE(Deserialize(reader, value));
    CHECK(reader.GetError() == ArchiveError::Overflow);
  };

  Map<u32, u32> map{};
  HashSet<u32> set{};
  OrderedSet<u32> ordered{};
  RingQueue<u32> queue{};
  Bitset bits{};

  check(map);
  check(set);
  check(ordered);
  check(queue);
  check(bits);

  // The maximum value remains valid when decoded as an ordinary scalar.
  u64 scalar{0};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, scalar));
  CHECK(scalar == static_cast<u64>(kInvalidSize));
}

TEST_CASE("Serialization size calculations preserve boundary counts",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  static_assert(kF32SignificandBitCount == 24);
  static_assert(kF32MaxConsecutiveInteger == 16777216);
  static_assert(math::DivideRoundUp(0, kCharBit) == 0);
  static_assert(math::DivideRoundUp(kCharBit, kCharBit) == 1);
  static_assert(math::DivideRoundUp(kCharBit + 1, kCharBit) == 2);
  static_assert(math::DivideRoundUp(kUSizeMax, 1) == kUSizeMax);
  static_assert(math::DivideRoundUp(kUSizeMax, kCharBit) ==
                kUSizeMax / kCharBit + 1);

  // Check the budget calculation at the exact limit without allocating.
  BinaryReader at_limit{nullptr, 0, nullptr, kUSizeMax, kUSizeMax};

  CHECK(container_detail::ClaimHashTableStorage<u32>(
      at_limit, kF32MaxConsecutiveInteger));

  u8 bytes[sizeof(u64)]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, u64{kF32MaxConsecutiveInteger} + 1));

  BinaryReader reader{bytes, sizeof(bytes), &memory::GetDefaultAllocator(),
                      kUSizeMax, kUSizeMax};
  HashSet<u32> set{};
  CHECK_FALSE(Deserialize(reader, set));
  CHECK(reader.GetError() == ArchiveError::LimitExceeded);
  CHECK(set.IsEmpty());
}

TEST_CASE("Bulk scalar arrays preserve scalar wire encoding",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  auto check = [&]<typename T>(T first, T second) {
    Array<T> input{allocator};
    input.PushLast(first);
    input.PushLast(second);

    u8 actual[8 + 2 * sizeof(T)]{}, expected[sizeof(actual)]{};
    BinaryWriter reference{expected, sizeof(expected)};
    REQUIRE(Serialize(reference, u64{2}));
    REQUIRE(Serialize(reference, first));
    REQUIRE(Serialize(reference, second));

    usize size{0};
    REQUIRE(GetSerializedSize(input, size));
    REQUIRE(size == sizeof(actual));

    BinaryWriter writer{actual, sizeof(actual)};
    REQUIRE(Serialize(writer, input));
    CHECK(comet::memory::CompareMemory(actual, expected, size) == 0);

    Array<T> output{};
    BinaryReader reader{actual, size, allocator, 128, 2};
    REQUIRE(Deserialize(reader, output));
    REQUIRE(output.GetSize() == 2);
    CHECK(comet::memory::CompareMemory(input.GetData(), output.GetData(),
                                       2 * sizeof(T)) == 0);

    BinaryReader truncated{actual, size - 1, allocator, 128, 2};
    CHECK_FALSE(Deserialize(truncated, output));
    CHECK(output.GetSize() == 2);
  };

  check(u8{0xff}, u8{0});
  check(s16{-123}, s16{456});
  check(u32{0x12345678}, u32{0xffffffff});
  check(s64{-1}, s64{123});
  check(f32{-0.0f}, std::bit_cast<f32>(u32{0x7fc01234}));
  check(f64{-0.0}, f64{3.25});

  StaticArray<bool, 2> flags{};
  const u8 invalid[]{1, 2};
  BinaryReader reader{invalid, sizeof(invalid)};
  CHECK_FALSE(Deserialize(reader, flags));
  CHECK(reader.GetError() == ArchiveError::InvalidValue);

  Array<u32> empty{};
  u8 bytes[8]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, empty));

  BinaryReader empty_reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(empty_reader, empty));
}

TEST_CASE("Exact deserialization publishes only complete values",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  StaticArray<u32, 2> output{7, 9};
  const u8 bytes[]{1, 0, 0, 0, 2, 0, 0, 0, 0xff};
  BinaryReader truncated{bytes, 7};
  CHECK_FALSE(DeserializeExact(truncated, output));
  CHECK(output[0] == 7);
  CHECK(output[1] == 9);

  BinaryReader trailing{bytes, sizeof(bytes)};
  CHECK_FALSE(DeserializeExact(trailing, output));
  CHECK(trailing.GetError() == ArchiveError::TrailingBytes);
  CHECK(output[0] == 7);
  CHECK(output[1] == 9);

  BinaryReader exact{bytes, 8};
  REQUIRE(DeserializeExact(exact, output));
  CHECK(output[0] == 1);
  CHECK(output[1] == 2);

  StaticArray<StaticArray<u32, 2>, 1> nested{};
  BinaryReader shallow{bytes, 8, nullptr, 0, 0, 1};
  CHECK_FALSE(Deserialize(shallow, nested));
  CHECK(shallow.GetError() == ArchiveError::LimitExceeded);
  CHECK(shallow.GetOffset() == 0);

  BinaryReader deep{bytes, 8, nullptr, 0, 0, 2};
  REQUIRE(DeserializeExact(deep, nested));
  CHECK(nested[0][1] == 2);
}

TEST_CASE("Exact array decoding rejects every truncated prefix",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  Array<u32> input{allocator};
  input.PushLast(u32{42});
  input.PushLast(u32{99});

  u8 bytes[16]{};
  BinaryWriter writer{bytes, sizeof(bytes)};

  REQUIRE(Serialize(writer, input));

  for (usize size{0}; size < sizeof(bytes); ++size) {
    Array<u32> output{allocator};
    output.PushLast(u32{7});

    BinaryReader reader{bytes, size, allocator, 128, 16};
    CHECK_FALSE(Deserialize(reader, output));
    CHECK_FALSE(reader.IsValid());
    REQUIRE(output.GetSize() == 1);
    CHECK(output[0] == 7);
  }
}

TEST_CASE("Boolean arrays validate the byte count and individual values",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  u8 bytes[sizeof(u64) + 2]{2};
  bytes[sizeof(u64)] = 1;
  Array<bool> output{allocator};
  BinaryReader truncated{bytes, sizeof(bytes) - 1, allocator, 64, 2};
  CHECK_FALSE(Deserialize(truncated, output));
  CHECK(truncated.GetError() == ArchiveError::OutOfBounds);
  CHECK(truncated.GetRemainingStorage() == 64);
  CHECK(truncated.GetRemainingElements() == 2);

  BinaryReader valid{bytes, sizeof(bytes), allocator, 64, 2};
  REQUIRE(DeserializeExact(valid, output));
  REQUIRE(output.GetSize() == 2);
  CHECK(output[0]);
  CHECK_FALSE(output[1]);

  bytes[sizeof(u64) + 1] = 2;
  BinaryReader invalid{bytes, sizeof(bytes), allocator, 64, 2};
  CHECK_FALSE(Deserialize(invalid, output));
  CHECK(invalid.GetError() == ArchiveError::InvalidValue);
  REQUIRE(output.GetSize() == 2);
  CHECK_FALSE(output[1]);
}

TEST_CASE("Asset references own and serialize only their path",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;
  using Ref = AssetRef<asset::Model>;
  constexpr auto properties{reflection::ReflectionTraits<Ref>::GetProperties()};
  static_assert(properties.Get<0>().member == &Ref::path);

  Ref model{TString{COMET_TCHAR("models/characters/eve.fbx")}};
  REQUIRE(model.IsValid());
  u8 bytes[64]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, model));
  CHECK(writer.GetOffset() == sizeof(u64) + model.path.GetLength());

  auto& allocator{memory::GetDefaultAllocator()};
  BinaryReader plain{bytes, writer.GetOffset(), &allocator, 128, 128};
  TString path{};
  REQUIRE(Deserialize(plain, path));
  CHECK(plain.GetRemainingSize() == 0);
  CHECK(path == model.path);

  Ref decoded{};
  BinaryReader truncated{bytes, writer.GetOffset() - 1, &allocator, 128, 128};
  CHECK_FALSE(Deserialize(truncated, decoded));
  BinaryReader reader{bytes, writer.GetOffset(), &allocator, 128, 128};
  REQUIRE(Deserialize(reader, decoded));
  model.path[0] = COMET_TCHAR('/');
  CHECK_FALSE(model.IsValid());
  CHECK(decoded.path == path);
  CHECK(decoded.IsValid());
}

TEST_CASE("Heap strings retain their decoding allocator",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  struct TrackingAllocator : memory::Allocator {
    usize live{0};
    void* AllocateAligned(usize size, memory::Alignment alignment) override {
      auto* ptr{memory::GetDefaultAllocator().AllocateAligned(size, alignment)};
      ++live;
      return ptr;
    }

    void Deallocate(void* ptr) override {
      --live;
      memory::GetDefaultAllocator().Deallocate(ptr);
    }
  } allocator;

  u8 bytes[40]{32};

  for (usize i{8}; i < sizeof(bytes); ++i) bytes[i] = 'a';

  {
    TString output{};
    BinaryReader missing{bytes, sizeof(bytes), nullptr, 1024, 128};
    CHECK_FALSE(Deserialize(missing, output));
    CHECK(missing.GetError() == ArchiveError::MissingAllocator);

    BinaryReader reader{bytes, sizeof(bytes), &allocator, 1024, 128};
    REQUIRE(Deserialize(reader, output));
    CHECK(allocator.live == 1);

    TString moved{std::move(output)};
    moved.Reserve(128);
    CHECK(allocator.live == 1);

    moved.Resize(2);
    moved.TrimCapacity();
    CHECK(allocator.live == 0);

    moved.Resize(64);
    CHECK(allocator.live == 1);
  }

  CHECK(allocator.live == 0);
}

TEST_CASE("Map entries consume composite depth", "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  auto* allocator{&memory::GetDefaultAllocator()};
  const u8 bytes[]{1, 0, 0, 0, 0, 0, 0, 0, 7, 0, 0, 0, 9, 0, 0, 0};
  Map<u32, u32> output{};
  BinaryReader shallow{bytes, sizeof(bytes), allocator, 1024, 16, 1};
  CHECK_FALSE(Deserialize(shallow, output));
  CHECK(shallow.GetError() == ArchiveError::LimitExceeded);

  BinaryReader deep{bytes, sizeof(bytes), allocator, 1024, 16, 2};
  REQUIRE(DeserializeExact(deep, output));
  CHECK(output.Get(7) == 9);
}

TEST_CASE("Character code units preserve their wire representation",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  const auto narrow{std::bit_cast<schar>(u8{0xa9})};
  const auto wide{static_cast<wchar>(0xd83d)};
  u8 bytes[5]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(Serialize(writer, narrow));
  REQUIRE(Serialize(writer, wide));
  CHECK(bytes[0] == 0xa9);
  CHECK(bytes[1] == 0x3d);
  CHECK(bytes[2] == 0xd8);
  CHECK(bytes[3] == 0);
  CHECK(bytes[4] == 0);

  schar narrow_output{0};
  wchar wide_output{};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(Deserialize(reader, narrow_output));
  REQUIRE(Deserialize(reader, wide_output));
  CHECK(narrow_output == narrow);
  CHECK(wide_output == wide);
}

TEST_CASE("Text buffers decode without allocation", "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  const schar input[]{'A',
                      '\0',
                      std::bit_cast<schar>(u8{0xf0}),
                      std::bit_cast<schar>(u8{0x9f}),
                      std::bit_cast<schar>(u8{0x98}),
                      std::bit_cast<schar>(u8{0x80})};

  u8 bytes[14]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(SerializeText(writer, input, sizeof(input)));
  CHECK(writer.GetOffset() == sizeof(bytes));
  CHECK(bytes[0] == sizeof(input));

  wchar wide[5]{};
  usize length{0};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(DeserializeText(reader, wide, 5, length));
  CHECK(length == (sizeof(wchar) == 2 ? 4 : 3));
  CHECK(wide[length] == 0);

  u8 roundtrip[14]{};
  BinaryWriter again{roundtrip, sizeof(roundtrip)};
  REQUIRE(SerializeText(again, wide, length));
  CHECK(comet::memory::CompareMemory(bytes, roundtrip, sizeof(bytes)) == 0);

  schar output[7]{'x'};
  usize output_length{1};
  BinaryReader small{bytes, sizeof(bytes)};
  CHECK_FALSE(DeserializeText(small, output, 6, output_length));
  CHECK(output[0] == 'x');
  CHECK(output_length == 1);

  for (usize size{0}; size < sizeof(bytes); ++size) {
    BinaryReader truncated{bytes, size};
    CHECK_FALSE(DeserializeText(truncated, output, 7, output_length));
    CHECK(output[0] == 'x');
    CHECK(output_length == 1);
  }

  bytes[13] = 0xff;
  BinaryReader invalid{bytes, sizeof(bytes)};
  CHECK_FALSE(DeserializeText(invalid, output, 7, output_length));
  CHECK(output[0] == 'x');
  CHECK(output_length == 1);

  bytes[13] = 0x80;
  BinaryReader exact{bytes, sizeof(bytes)};
  REQUIRE(DeserializeText(exact, output, 7, output_length));
  CHECK(output_length == sizeof(input));
  CHECK(comet::memory::CompareMemory(input, output, sizeof(input)) == 0);
  CHECK(output[6] == 0);
}

TEST_CASE("Heap string constructors reserve before copying",
          "[prism][serialization]") {
  using namespace comet;

  const TString filled{usize{128}, COMET_TCHAR('a')};
  const TString copied{filled};
  const TString from_pointer{filled.GetCTStr(), filled.GetLength()};
  const TString from_range{filled.GetCTStr(),
                           filled.GetCTStr() + filled.GetLength()};

  CHECK(copied == filled);
  CHECK(from_pointer == filled);
  CHECK(from_range == filled);
}

TEST_CASE("String allocator bindings follow ownership transfers",
          "[prism][serialization]") {
  using namespace comet;

  struct TrackingAllocator : memory::Allocator {
    void* live_ptr{};

    void* AllocateAligned(usize size, memory::Alignment alignment) override {
      auto* ptr{memory::GetDefaultAllocator().AllocateAligned(size, alignment)};
      // This test uses one live allocation per allocator except during growth.
      live_ptr = ptr;
      ++allocations;
      return ptr;
    }

    void Deallocate(void* ptr) override {
      CHECK(ptr == live_ptr);
      live_ptr = nullptr;
      ++deallocations;
      memory::GetDefaultAllocator().Deallocate(ptr);
    }

    usize allocations{0}, deallocations{0};
  } first, second;

  {
    auto source{TString::WithAllocator(&first)};
    source.Resize(64);

    for (usize i{0}; i < source.GetLength(); ++i) {
      source[i] = COMET_TCHAR('a');
    }

    auto destination{TString::WithAllocator(&second)};
    destination.Resize(64);
    destination = std::move(source);
    CHECK(second.deallocations == 1);
    CHECK(first.deallocations == 0);
    CHECK(source.IsEmpty());

    destination.Release();
    CHECK(first.deallocations == 1);

    destination.Resize(64);

    for (usize i{0}; i < destination.GetLength(); ++i) {
      destination[i] = COMET_TCHAR('b');
    }

    CHECK(first.allocations == 2);

    auto copy{TString::WithAllocator(&second)};
    copy = destination;
    CHECK(second.allocations == 2);
    CHECK(copy.GetLength() == destination.GetLength());
  }

  CHECK(first.allocations == first.deallocations);
  CHECK(second.allocations == second.deallocations);
}

TEST_CASE("UTF-8 scalar boundaries preserve canonical bytes",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  const struct {
    u32 code;
    usize size;
    u8 bytes[4];
  } cases[]{
      {0x0000, 1, {0x00}},
      {0x007f, 1, {0x7f}},
      {0x0080, 2, {0xc2, 0x80}},
      {0x07ff, 2, {0xdf, 0xbf}},
      {0x0800, 3, {0xe0, 0xa0, 0x80}},
      {0xd7ff, 3, {0xed, 0x9f, 0xbf}},
      {0xe000, 3, {0xee, 0x80, 0x80}},
      {0xffff, 3, {0xef, 0xbf, 0xbf}},
      {0x10000, 4, {0xf0, 0x90, 0x80, 0x80}},
      {0x10ffff, 4, {0xf4, 0x8f, 0xbf, 0xbf}},
  };

  for (const auto& entry : cases) {
    CAPTURE(entry.code);
    usize offset{0};
    u32 code{0};

    REQUIRE(unicode::DecodeUtf8(entry.bytes, entry.size, offset, code));
    CHECK(code == entry.code);
    CHECK(offset == entry.size);
    CHECK(unicode::GetUtf8Size(code) == entry.size);

    u8 encoded[4]{};
    REQUIRE(unicode::EncodeUtf8(code, encoded) == entry.size);
    CHECK(comet::memory::CompareMemory(encoded, entry.bytes, entry.size) == 0);

    u8 wire[12]{static_cast<u8>(entry.size)};
    comet::memory::CopyMemory(wire + 8, entry.bytes, entry.size);
    wchar wide[3]{};
    usize length{0};
    BinaryReader reader{wire, 8 + entry.size};
    REQUIRE(DeserializeText(reader, wide, 3, length));
    CHECK(length == (sizeof(wchar) == 2 && code >= 0x10000 ? 2 : 1));
    CHECK(wide[length] == 0);

    SizeArchive measure{};
    REQUIRE(SerializeText(measure, wide, length));
    CHECK(measure.GetOffset() == 8 + entry.size);

    u8 actual[12]{};
    BinaryWriter writer{actual, sizeof(actual)};
    REQUIRE(SerializeText(writer, wide, length));
    CHECK(writer.GetOffset() == measure.GetOffset());
    CHECK(comet::memory::CompareMemory(actual, wire, writer.GetOffset()) == 0);
  }
}

TEST_CASE("Malformed UTF-8 is rejected before publishing text",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;
  const struct {
    usize size;
    u8 bytes[4];
  } cases[]{
      {1, {0x80}},                    // Stray continuation.
      {1, {0xff}},                    // Invalid leading byte.
      {2, {0xc0, 0x80}},              // Overlong two-byte sequence.
      {3, {0xe0, 0x9f, 0xbf}},        // Overlong three-byte sequence.
      {4, {0xf0, 0x8f, 0xbf, 0xbf}},  // Overlong four-byte sequence.
      {3, {0xed, 0xa0, 0x80}},        // High surrogate.
      {3, {0xed, 0xbf, 0xbf}},        // Low surrogate.
      {4, {0xf4, 0x90, 0x80, 0x80}},  // Above Unicode maximum.
      {4, {0xf5, 0x80, 0x80, 0x80}},  // Invalid leading byte.
      {2, {0xc2, 0x41}},              // Invalid continuation.
      {1, {0xc2}},                    // Incomplete two-byte sequence.
      {2, {0xe2, 0x82}},              // Incomplete three-byte sequence.
      {3, {0xf0, 0x9f, 0x98}},        // Incomplete four-byte sequence.
  };

  for (const auto& entry : cases) {
    CAPTURE(entry.size, entry.bytes[0]);
    u8 wire[13]{static_cast<u8>(entry.size + 1)};
    wire[8] = 'A';
    comet::memory::CopyMemory(wire + 9, entry.bytes, entry.size);

    const auto size{9 + entry.size};
    schar narrow[]{'x', 'y', 'z', 0, 0, 0};
    wchar wide[]{L'x', L'y', L'z', 0, 0, 0};
    usize length{3};
    BinaryReader narrow_reader{wire, size};
    CHECK_FALSE(DeserializeText(narrow_reader, narrow, 6, length));
    CHECK(narrow_reader.GetError() == ArchiveError::InvalidValue);
    CHECK(length == 3);
    CHECK(narrow[0] == 'x');
    CHECK(narrow[1] == 'y');
    CHECK(narrow[2] == 'z');

    BinaryReader wide_reader{wire, size};
    CHECK_FALSE(DeserializeText(wide_reader, wide, 6, length));
    CHECK(wide_reader.GetError() == ArchiveError::InvalidValue);
    CHECK(length == 3);
    CHECK(wide[0] == L'x');
    CHECK(wide[1] == L'y');
    CHECK(wide[2] == L'z');

    TString output{COMET_TCHAR("old")};
    BinaryReader reader{wire, size};
    CHECK_FALSE(Deserialize(reader, output));
    CHECK(reader.GetError() == ArchiveError::InvalidValue);
    CHECK(output == COMET_TCHAR("old"));

    SizeArchive measure{};
    CHECK_FALSE(SerializeText(measure, reinterpret_cast<const schar*>(wire + 8),
                              entry.size + 1));
    CHECK(measure.GetError() == ArchiveError::InvalidValue);
    CHECK(measure.GetOffset() == 0);
  }
}

TEST_CASE("Native wide text rejects invalid Unicode scalars",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  const wchar cases[][2]{
      {static_cast<wchar>(0xd800), L'A'},
      {static_cast<wchar>(0xdc00), L'A'},
      {static_cast<wchar>(0xd800), static_cast<wchar>(0xd800)},
  };

  for (const auto& input : cases) {
    SizeArchive measure{};
    CHECK_FALSE(SerializeText(measure, input, 2));
    CHECK(measure.GetError() == ArchiveError::InvalidValue);
    CHECK(measure.GetOffset() == 0);
  }

  if constexpr (sizeof(wchar) == 4) {
    const wchar input[]{static_cast<wchar>(0x110000)};
    SizeArchive measure{};
    CHECK_FALSE(SerializeText(measure, input, 1));
    CHECK(measure.GetError() == ArchiveError::InvalidValue);
  }
}

TEST_CASE("Empty text requires only terminator storage",
          "[prism][serialization]") {
  using namespace comet;
  using namespace comet::serialization;

  u8 bytes[8]{};
  BinaryWriter writer{bytes, sizeof(bytes)};
  REQUIRE(SerializeText(writer, static_cast<const schar*>(nullptr), 0));
  CHECK(writer.GetOffset() == sizeof(bytes));

  schar output{'x'};
  usize length{1};
  BinaryReader reader{bytes, sizeof(bytes)};
  REQUIRE(DeserializeText(reader, &output, 1, length));
  CHECK(output == 0);
  CHECK(length == 0);

  BinaryReader invalid{bytes, sizeof(bytes)};
  CHECK_FALSE(DeserializeText(invalid, &output, 0, length));
  CHECK(invalid.GetError() == ArchiveError::InvalidBuffer);
}

TEST_CASE(
    "Reflected masks preserve their distinct bit enums", "[prism][generated]") {
  using namespace prism_test::values;
  static_assert(std::is_same_v<Access, comet::u8>);
  static_assert(std::is_same_v<SwitchFlags, comet::u8>);
  static_assert(comet::reflection::Reflected<MaskPair>);

  constexpr auto properties{
      comet::reflection::ReflectionTraits<MaskPair>::GetProperties()};
  using First = std::remove_cvref_t<decltype(properties.Get<0>())>;
  using Second = std::remove_cvref_t<decltype(properties.Get<1>())>;
  static_assert(std::is_same_v<First::FlagBits, AccessFlagBits>);
  static_assert(std::is_same_v<Second::FlagBits, SwitchFlagBits>);

  MaskPair pair{};
  CHECK(pair.access == kAccessFlagBitsAll);
  CHECK(pair.options == kSwitchFlagBitsNone);
  pair.count = 255;
  REQUIRE(ValidatePrism(pair));

  pair.options = kSwitchFlagBitsActive;
  CHECK_FALSE(ValidatePrism(pair));
  pair.count = 1;
  CHECK(ValidatePrism(pair));
  pair.access = pair.options;
  CHECK_FALSE(ValidatePrism(pair));
}

TEST_CASE(
    "Prism validates sparse flag masks and conditional equality identically",
    "[prism][generated][value]") {
  using namespace prism_test::values;
  static_assert(sizeof(Access) == 1);
  static_assert(
      kAccessFlagBitsAll == (kAccessFlagBitsRead | kAccessFlagBitsWrite));
  static_assert(ValidatePrism(kAccessFlagBitsAll));
  static_assert(!ValidatePrism(kAccessFlagBitsRetired));
  static_assert(!ValidatePrism(kAccessFlagBitsNone));

  Transfer transfer{};
  CHECK(transfer.access == kAccessFlagBitsNone);
  CHECK_FALSE(ValidatePrism(transfer));
  transfer.access = kAccessFlagBitsRead;
  transfer.access |= kAccessFlagBitsWrite;
  CHECK((transfer.access & kAccessFlagBitsRead) == kAccessFlagBitsRead);
  CHECK(transfer.count == 255);
  REQUIRE(ValidatePrism(transfer));

  prism::ValidationDiagnostic diagnostic{};
  transfer.count = 0;
  REQUIRE_FALSE(ValidatePrism(transfer, diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::NotEqual);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 0);

  transfer.mode = Mode::Reverse;
  REQUIRE_FALSE(ValidatePrism(transfer, diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Equal);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 3);

  transfer.count = 3;
  REQUIRE(ValidatePrism(transfer));

  std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
  REQUIRE(input);
  const std::string json{std::istreambuf_iterator<char>{input}, {}};
  const prism::schema::Source sources[]{{"value_fixture", json}};
  prism::schema::Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));
  const auto* type{registry.FindType("prism_test.values.Transfer")};
  REQUIRE(type);

  const prism::schema::ValueCodec codec{};
  prism::schema::Value value{};
  std::vector<std::uint8_t> bytes{};
  REQUIRE(codec.Parse(*type, R"({"access":["write","read"]})", value, error));
  REQUIRE(codec.Serialize(*type, value, bytes, error));
  CHECK(bytes == std::vector<std::uint8_t>{5, 7, 255});

  REQUIRE(codec.Parse(*type, R"({"access":["all"]})", value, error));
  std::vector<std::uint8_t> combined{};
  REQUIRE(codec.Serialize(*type, value, combined, error));
  CHECK(combined == bytes);

  REQUIRE_FALSE(codec.Parse(
      *type, R"({"access":["all"],"count":0})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::NotEqual);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 0);

  for (const auto* invalid :
       {R"({"access":[]})", R"({"access":["read","read"]})",
        R"({"access":["all","read"]})", R"({"access":["Retired"]})",
        R"({"access":"read"})", R"({"access":["read"],"mode":"reverse"})"}) {
    CAPTURE(invalid);
    CHECK_FALSE(codec.Parse(*type, invalid, value, error));
  }

  bytes = {5, 0xfe, 3};
  REQUIRE(codec.Deserialize(*type, bytes, value, error));
  bytes[2] = 4;
  REQUIRE_FALSE(codec.Deserialize(*type, bytes, value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Equal);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 3);
  CHECK(diagnostic.GetProperty() == "count");

  bytes[2] = 3;
  for (const auto mask : {0, 3, 8, 255}) {
    bytes[0] = static_cast<std::uint8_t>(mask);
    transfer.access = static_cast<Access>(mask);
    CHECK_FALSE(ValidatePrism(transfer));
    CHECK_FALSE(codec.Deserialize(*type, bytes, value, error, &diagnostic));
    CHECK(diagnostic.violation.rule == prism::ValidationRule::Flags);
  }
}

TEST_CASE(
    "Prism enums share authored names, validation and storage",
    "[prism][generated][value]") {
  using namespace prism_test::values;
  Motor motor{};
  REQUIRE(motor.mode == Mode::Forward);

  CHECK_FALSE(TryParsePrismEnum("Reverse", motor.mode));
  CHECK_FALSE(TryParsePrismEnum("Unknown", motor.mode));
  CHECK(motor.mode == Mode::Forward);

  REQUIRE(TryParsePrismEnum("reverse", motor.mode));
  CHECK(motor.mode == Mode::Reverse);
  CHECK(std::string_view{GetPrismEnumName(motor.mode)} == "reverse");
  CHECK(GetPrismEnumName(Mode::Unknown) == nullptr);

  prism::ValidationDiagnostic diagnostic{};
  REQUIRE_FALSE(ValidatePrism(motor, diagnostic));
  CHECK(diagnostic.GetProperty() == "speed");

  motor.speed = 1;
  REQUIRE(ValidatePrism(motor, diagnostic));

  std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
  REQUIRE(input);

  const std::string json{std::istreambuf_iterator<char>{input}, {}};
  const prism::schema::Source sources[]{{"value_fixture", json}};
  prism::schema::Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));

  const auto* type{registry.FindType("prism_test.values.Motor")};
  REQUIRE(type);

  const prism::schema::ValueCodec codec{};
  prism::schema::Value value{};
  std::vector<std::uint8_t> bytes{};
  REQUIRE(codec.Parse(*type, "{}", value, error));
  REQUIRE(codec.Serialize(*type, value, bytes, error));
  CHECK(bytes == std::vector<std::uint8_t>{7, 0});

  for (const auto* invalid :
       {R"({"mode":7})", R"({"mode":"Unknown"})", R"({"mode":"Reverse"})",
        R"({"mode":"reverse"})"}) {
    CAPTURE(invalid);
    CHECK_FALSE(codec.Parse(*type, invalid, value, error));
  }

  REQUIRE(codec.Parse(*type, R"({"mode":"reverse","speed":1})", value, error));
  REQUIRE(codec.Serialize(*type, value, bytes, error));
  REQUIRE(bytes == std::vector<std::uint8_t>{0xfe, 1});

  comet::u8 storage[2]{};
  comet::serialization::BinaryWriter writer{storage, sizeof(storage)};
  REQUIRE(comet::serialization::Serialize(writer, motor));
  CHECK(storage[0] == bytes[0]);
  CHECK(storage[1] == bytes[1]);

  prism::schema::Value decoded{};
  REQUIRE(codec.Deserialize(*type, bytes, decoded, error));
  CHECK(decoded == value);

  for (const auto invalid : {Mode::Unknown, static_cast<Mode>(3)}) {
    motor.mode = invalid;
    REQUIRE_FALSE(ValidatePrism(motor, diagnostic));
    CHECK(diagnostic.violation.rule == prism::ValidationRule::EnumMember);
    CHECK(diagnostic.GetPath() == "prism_test.values.Motor.mode");

    bytes[0] = static_cast<std::uint8_t>(invalid);
    REQUIRE_FALSE(codec.Deserialize(*type, bytes, decoded, error, &diagnostic));
    CHECK(diagnostic.violation.rule == prism::ValidationRule::EnumMember);
    CHECK(diagnostic.GetPath() == "prism_test.values.Motor.mode");
    CHECK(decoded == value);
  }
}

TEST_CASE(
    "Dynamic and generated Prism records share the same bytes",
    "[prism][generated][value]") {
  using prism_test::values::Record;
  constexpr auto properties{
      comet::reflection::ReflectionTraits<Record>::GetProperties()};
  static_assert(std::string_view{properties.Get<2>().name} == "id");
  static_assert(
      std::string_view{properties.Get<2>().GetAuthoredName()} == "key");
  static_assert(properties.Get<2>().authoring.is_required);
  static_assert(!properties.Get<0>().authoring.is_required);

  std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
  REQUIRE(input);

  const std::string json{std::istreambuf_iterator<char>{input}, {}};
  const prism::schema::Source sources[]{{"value_fixture", json}};
  prism::schema::Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));

  const auto* type{registry.FindType("prism_test.values.Record")};
  REQUIRE(type);

  using Traits = comet::reflection::ReflectionTraits<Record>;
  static_assert(
      std::string_view{Traits::FindPropertyMetadata("id", "editor.label")} ==
      "Identifier");
  static_assert(Traits::FindPropertyMetadata("key", "editor.label") == nullptr);
  static_assert(Traits::FindMetadata("missing") == nullptr);
  static_assert(
      std::string_view{Traits::FindMetadata("scene.component")}.empty());
  constexpr std::string_view kLabel{"\303\211cran \"A\""};
  static_assert(
      std::string_view{Traits::FindMetadata("editor.label")} == kLabel);

  CHECK_FALSE(type->metadata.Find("missing"));
  REQUIRE(type->metadata.Find("scene.component"));
  CHECK(std::string_view{type->metadata.Find("scene.component")}.empty());
  REQUIRE(type->metadata.Find("editor.label"));
  CHECK(std::string_view{type->metadata.Find("editor.label")} == kLabel);

  REQUIRE(type->FindProperty("id"));
  const auto* label{type->FindProperty("id")->metadata.Find("editor.label")};
  REQUIRE(label);
  CHECK(std::string_view{label} == "Identifier");
  CHECK_FALSE(type->FindProperty("key"));

  const prism::schema::ValueCodec codec{};
  prism::schema::Value value{};
  REQUIRE(codec.Parse(
      *type, R"({"sample":{"weight":0.25},"key":18446744073709551615})", value,
      error));

  std::vector<std::uint8_t> bytes{};
  REQUIRE(codec.Serialize(*type, value, bytes, error));

  Record record{};
  comet::serialization::BinaryReader reader{bytes.data(), bytes.size()};
  REQUIRE(comet::serialization::Deserialize(reader, record));
  CHECK(reader.GetRemainingSize() == 0);
  CHECK(record.enabled);
  CHECK(record.sample.quantity == -2);
  CHECK(record.sample.weight == 0.25f);
  CHECK(record.id == comet::kU64Max);
  CHECK(record.offset == -2.5);

  comet::serialization::BinaryWriter writer{bytes.data(), bytes.size()};
  REQUIRE(comet::serialization::Serialize(writer, record));
  REQUIRE(writer.GetOffset() == bytes.size());
  prism::schema::Value decoded{};
  REQUIRE(codec.Deserialize(*type, bytes, decoded, error));
  CHECK(value == decoded);
}

TEST_CASE(
    "Conditional validation matches the loaded schema", "[prism][validation]") {
  using namespace prism_test::values;
  using prism::ValidationRule;
  ConditionalSettings settings{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(ValidatePrism(settings, diagnostic));

  settings.mode = Mode::Reverse;
  CHECK_FALSE(ValidatePrism(settings, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::ExclusiveMaximum);

  settings.delta = -1;
  settings.gain = -0.0f;
  CHECK_FALSE(ValidatePrism(settings, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::NotEqual);

  settings.gain = std::numeric_limits<float>::quiet_NaN();
  CHECK_FALSE(ValidatePrism(settings));

  settings.gain = -1;
  settings.delay = 1;
  CHECK_FALSE(ValidatePrism(settings, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::Equal);

  settings.delay = 0;
  REQUIRE(ValidatePrism(settings));

  // The key can be present even when its value is false.
  const auto present{[](std::string_view key) { return key == "explicit"; }};
  int lookups{0};
  const auto missing{[&lookups](const char*) {
    ++lookups;
    return false;
  }};

  diagnostic.Clear();
  CHECK_FALSE(ValidatePrismPresence(settings, missing, {nullptr, &diagnostic}));
  CHECK(lookups == 1);
  CHECK(diagnostic.violation.rule == ValidationRule::Required);
  CHECK(diagnostic.violation.GetMessageKey() == "settings.flag");
  CHECK(ValidatePrismPresence(settings, present, {}));

  settings.mode = Mode::Forward;
  CHECK(ValidatePrismPresence(settings, missing, {}));
  CHECK(lookups == 1);

  std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
  REQUIRE(input);

  const std::string json{std::istreambuf_iterator<char>{input}, {}};
  const prism::schema::Source sources[]{{"value_fixture", json}};
  prism::schema::Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));

  const auto* type{registry.FindType("prism_test.values.ConditionalSettings")};
  REQUIRE(type);

  const prism::schema::ValueCodec codec{};
  prism::schema::Value value{};
  REQUIRE(codec.Parse(*type, "{}", value, error));

  CHECK_FALSE(codec.Parse(
      *type, R"({"mode":"reverse","delta":-1,"gain":-1})", value, error,
      &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::Required);
  CHECK(diagnostic.GetPath() == "prism_test.values.ConditionalSettings.flag");
  CHECK(diagnostic.violation.GetMessageKey() == "settings.flag");

  REQUIRE(codec.Parse(
      *type, R"({"mode":"reverse","delta":-1,"gain":-1,"explicit":false})",
      value, error));

  std::vector<std::uint8_t> bytes{};
  REQUIRE(codec.Serialize(*type, value, bytes, error));
  REQUIRE(bytes.size() == 14);
  REQUIRE(codec.Deserialize(*type, bytes, value, error));

  // Corrupt the first byte of delay. Presence has no on-wire state.
  bytes[8] = 1;
  CHECK_FALSE(codec.Deserialize(*type, bytes, value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::Equal);
}

TEST_CASE(
    "Conditional lengths use the native size binding", "[prism][validation]") {
  using namespace comet;
  prism_test::generated::ConditionalList list{};
  list.ids = Array<u32>{&memory::GetDefaultAllocator()};
  REQUIRE(ValidatePrism(list));

  list.mode = 1;
  prism::ValidationDiagnostic diagnostic{};
  CHECK_FALSE(ValidatePrism(list, diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Nonempty);
  CHECK(diagnostic.GetProperty() == "label");

  list.label = TString{COMET_TCHAR("ok")};
  CHECK_FALSE(ValidatePrism(list, diagnostic));
  CHECK(diagnostic.GetProperty() == "ids");

  list.ids.PushLast(u32{0});
  CHECK(ValidatePrism(list));
}

TEST_CASE("Prism validates fields in declaration order", "[prism][validation]") {
  using namespace comet;
  prism_test::generated::ValidatedSettings value{};
  const char* invalid{nullptr};
  value.angle = std::numeric_limits<f32>::infinity();
  CHECK_FALSE(ValidatePrism(value, &invalid));
  REQUIRE(invalid != nullptr);
  CHECK(std::string_view{invalid} ==
        "prism_test.generated.ValidatedSettings.angle");

  value.angle = -180.0f;
  value.child.id = 1;
  value.ids = Array<u32>{&memory::GetDefaultAllocator()};
  CHECK_FALSE(ValidatePrism(value));

  value.label = TString{COMET_TCHAR("hello")};
  CHECK_FALSE(ValidatePrism(value));

  value.ids.PushLast(u32{1});
  REQUIRE(ValidatePrism(value, &invalid));
  CHECK(invalid == nullptr);

  value.angle = 180.0f;
  value.ids.PushLast(u32{2});
  REQUIRE(ValidatePrism(value));

  SECTION("Numeric bounds retain their native precision") {
    value.low = 1;
    CHECK_FALSE(ValidatePrism(value));

    value.low = std::numeric_limits<s64>::min();
    --value.high;
    CHECK(ValidatePrism(value));

    --value.high;
    CHECK_FALSE(ValidatePrism(value));
  }

  SECTION("Finite and range checks are independent") {
    value.angle = 181.0f;
    CHECK_FALSE(ValidatePrism(value));

    value.angle = 0.0f;
    value.weight = std::numeric_limits<f32>::infinity();
    CHECK_FALSE(ValidatePrism(value));
  }

  SECTION("A one-sided bound rejects NaN") {
    value.speed = std::numeric_limits<f64>::quiet_NaN();
    CHECK_FALSE(ValidatePrism(value));
  }

  SECTION("Length limits use the bound container API") {
    value.label = TString{COMET_TCHAR("\u00e9abc")};
    CHECK(ValidatePrism(value));

    value.label = TString{COMET_TCHAR("\u00e9abcd")};
    CHECK(ValidatePrism(value));

    value.label = TString{COMET_TCHAR("longer")};
    CHECK_FALSE(ValidatePrism(value));

    value.label = TString{COMET_TCHAR("ok")};
    value.ids.PushLast(u32{3});
    CHECK_FALSE(ValidatePrism(value));
  }

  SECTION("Imported records report the failing leaf") {
    value.child.id = 0;
    CHECK_FALSE(ValidatePrism(value, &invalid));
    REQUIRE(invalid != nullptr);
    CHECK(std::string_view{invalid} == "prism_test.generic.Item.id");
  }
}

TEST_CASE("Prism follows nested sequences of records", "[prism][validation]") {
  using namespace comet;
  auto* allocator{&memory::GetDefaultAllocator()};
  prism_test::generated::GenericFixture value{};
  value.nested = Array<Array<prism_test::generic::Item>>{allocator};
  auto& item{value.nested.EmplaceLast(allocator).EmplaceLast()};
  const char* invalid{nullptr};
  CHECK_FALSE(ValidatePrism(value, &invalid));
  REQUIRE(invalid != nullptr);
  CHECK(std::string_view{invalid} == "prism_test.generic.Item.id");

  item.id = 1;
  CHECK(ValidatePrism(value, &invalid));
  CHECK(invalid == nullptr);
}

TEST_CASE("Generated validators report item indices", "[prism][validation]") {
  using namespace comet;
  using prism::ValidationRule;
  auto* allocator{&memory::GetDefaultAllocator()};
  prism_test::generated::ItemLimits value{};
  value.colors[0] = math::Vec3{1.0f};
  value.colors[1] = math::Vec3{0.0f};
  value.rows = Array<Array<u8>>{allocator};
  value.names = Array<TString>{allocator};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(ValidatePrism(value));

  value.rows.EmplaceLast(allocator).PushLast(u8{1});
  auto& row{value.rows.EmplaceLast(allocator)};
  REQUIRE_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.GetPath() == "prism_test.generated.ItemLimits.rows[1]");
  CHECK(diagnostic.violation.rule == ValidationRule::Nonempty);

  row.PushLast(u8{1});
  row.PushLast(u8{11});
  const char* property{nullptr};
  REQUIRE_FALSE(ValidatePrism(value, &property, &diagnostic));
  REQUIRE(property != nullptr);
  CHECK(std::string_view{property} == "prism_test.generated.ItemLimits.rows");
  CHECK(diagnostic.GetPath() == "prism_test.generated.ItemLimits.rows[1][1]");
  CHECK(diagnostic.violation.rule == ValidationRule::Maximum);
  CHECK(diagnostic.violation.GetMessageKey() == "score.limit");

  row[1] = 10;
  REQUIRE(ValidatePrism(value));
  SECTION("nested byte limit") {
    row.PushLast(u8{1});
    REQUIRE_FALSE(ValidatePrism(value, diagnostic));
    CHECK(diagnostic.GetPath() == "prism_test.generated.ItemLimits.rows[1]");
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  }

  SECTION("component path in a fixed array") {
    value.colors[1].y = -1.0f;
    REQUIRE_FALSE(ValidatePrism(value, diagnostic));
    CHECK(
        diagnostic.GetPath() == "prism_test.generated.ItemLimits.colors[1].y");
    CHECK(diagnostic.violation.rule == ValidationRule::Minimum);
  }

  SECTION("UTF-8 length and bytes on each string") {
    value.names.EmplaceLast(COMET_TCHAR("\u00e9"));
    REQUIRE(ValidatePrism(value));
    value.names.EmplaceLast(COMET_TCHAR("ab"));
    REQUIRE_FALSE(ValidatePrism(value, diagnostic));
    CHECK(diagnostic.GetPath() == "prism_test.generated.ItemLimits.names[1]");
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
    value.names[1] = TString{COMET_TCHAR("\U0001f600")};
    REQUIRE_FALSE(ValidatePrism(value, diagnostic));
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  }
}

TEST_CASE(
    "Generated validators count text and encoded elements separately",
    "[prism][validation]") {
  using namespace comet;
  using namespace prism_test::generated;
  using prism::ValidationRule;
  prism::ValidationDiagnostic diagnostic{};
  Packet packet{};
  packet.name = TString{COMET_TCHAR("a\U0001f600")};
  packet.rows = Array<PacketRow>{&memory::GetDefaultAllocator()};
  REQUIRE(ValidatePrism(packet));

  // The row contains a u16 and a string with an eight-byte length prefix.
  auto& row{packet.rows.EmplaceLast()};
  row.label = TString{COMET_TCHAR("\u00e9")};
  REQUIRE(ValidatePrism(packet));

  row.label = TString{COMET_TCHAR("\u00e9a")};
  REQUIRE_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 13);

  packet.name = TString{COMET_TCHAR("\u65e5\u65e5")};
  REQUIRE_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "name.bytes");

  packet.name = TString{COMET_TCHAR("abc")};
  REQUIRE_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
}

TEST_CASE(
    "Path limits use Unicode scalars and nested wire sizes",
    "[prism][validation]") {
  using namespace comet;
  using prism::ValidationRule;
  prism::ValidationDiagnostic diagnostic{};
  prism_test::generated::Manifest manifest{};
  manifest.path = TString{COMET_TCHAR("caf\u00e9.txt")};
  REQUIRE(ValidatePrism(manifest));

  SECTION("The byte limit takes precedence when both limits fail") {
    manifest.path = TString{COMET_TCHAR("cafe\u0301.txt")};
    CHECK_FALSE(ValidatePrism(manifest, diagnostic));
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);

    manifest.path = TString{COMET_TCHAR("cafe1.txt")};
    CHECK_FALSE(ValidatePrism(manifest, diagnostic));
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
  }

  SECTION("Zero is an active byte limit") {
    manifest.reserved = TString{COMET_TCHAR("a")};
    CHECK_FALSE(ValidatePrism(manifest, diagnostic));
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
    CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 0);
  }

  SECTION("Nested counts are part of the outer array payload") {
    auto* allocator{&memory::GetDefaultAllocator()};
    manifest.groups = Array<Array<TString>>{allocator};
    manifest.groups.EmplaceLast(allocator).PushLast(manifest.path);
    REQUIRE(ValidatePrism(manifest));

    // The string and its enclosing group each contribute a u64 prefix.
    usize size{0};
    REQUIRE(serialization::GetSerializedSize(manifest.groups, size));
    CHECK(size == sizeof(u64) + 25);

    // Even an empty second group adds its count to the payload.
    manifest.groups.EmplaceLast(allocator);
    CHECK_FALSE(ValidatePrism(manifest, diagnostic));
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
    CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 33);
  }
}

TEST_CASE(
    "Generated diagnostics preserve values, bounds and indexed paths",
    "[prism][validation]") {
  using namespace comet;
  using prism::ValidationRule;
  prism::ValidationDiagnostic diagnostic{};
  prism_test::generated::ValidatedSettings value{};
  value.angle = 181.0f;
  REQUIRE_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.GetPath() == "prism_test.generated.ValidatedSettings.angle");
  CHECK(diagnostic.GetProperty() == "angle");
  CHECK(diagnostic.violation.rule == ValidationRule::Maximum);
  CHECK(std::get<float>(diagnostic.violation.actual) == 181.0f);
  CHECK(std::get<float>(diagnostic.violation.bound) == 180.0f);

  value.angle = 0.0f;
  value.high = kU64Max - 2;
  REQUIRE_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::Minimum);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == kU64Max - 2);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == kU64Max - 1);

  char reason[128]{};
  diagnostic.violation.Format(reason, sizeof(reason));
  CHECK(
      std::string_view{reason} ==
      "expected a minimum of 18446744073709551614, got 18446744073709551613");

  value.high = kU64Max;
  REQUIRE_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::Nonempty);
  value.label = TString{COMET_TCHAR("abcdef")};
  REQUIRE_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 6);

  auto* allocator{&memory::GetDefaultAllocator()};
  prism_test::generated::GenericFixture nested{};
  nested.nested = Array<Array<prism_test::generic::Item>>{allocator};
  nested.nested.EmplaceLast(allocator);
  auto& row{nested.nested.EmplaceLast(allocator)};
  row.EmplaceLast().id = 1;
  row.EmplaceLast().id = 1;
  row.EmplaceLast().id = 0;

  const char* property{nullptr};
  REQUIRE_FALSE(ValidatePrism(nested, &property, &diagnostic));
  CHECK(std::string_view{property} == "prism_test.generic.Item.id");
  CHECK(
      diagnostic.GetPath() ==
      "prism_test.generated.GenericFixture.nested[1][2].id");
  CHECK_FALSE(diagnostic.truncated);
  CHECK(diagnostic.violation.GetMessageKey() == "item.id");

  row[2].id = 2;
  REQUIRE(ValidatePrism(nested, &property, &diagnostic));
  CHECK(property == nullptr);
  CHECK(diagnostic.GetPath().empty());
  CHECK(diagnostic.violation.rule == ValidationRule::None);
}

TEST_CASE(
    "Generated validation keeps open endpoints strict", "[prism][validation]") {
  prism_test::generated::OpenInterval value{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(ValidatePrism(value));

  value.amount = -0.0f;
  CHECK_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMinimum);

  value.amount = 2.0f;
  CHECK_FALSE(ValidatePrism(value, diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMaximum);

  value.amount = 1.0f;
  --value.id;
  CHECK_FALSE(ValidatePrism(value));
}

TEST_CASE(
    "Prism reserves a terminator for a maximum-length diagnostic",
    "[prism][validation]") {
  const std::string text(prism::kMaxMessageBytes, 'x');
  prism::Violation violation{};
  violation.SetMessage(text, {});

  char output[prism::kValidationMessageCapacity]{};
  output[sizeof(output) - 1] = '!';
  CHECK(violation.Format(output, sizeof(output)) == text.size());
  CHECK(output[sizeof(output) - 1] == '\0');
  CHECK(std::string_view{output, text.size()} == text);

  char tiny[]{'!', '!'};
  CHECK(violation.Format(tiny, 1) == 0);
  CHECK(tiny[0] == '\0');
  CHECK(tiny[1] == '!');
}

TEST_CASE(
    "Prism messages agree across native, JSON and binary validation",
    "[prism][validation]") {
  using prism::ValidationRule;
  using prism_test::values::Lens;
  prism::ValidationDiagnostic native{};
  prism::ValidationDiagnostic dynamic{};
  constexpr std::string_view kText{"\303\211cran \"A\" \\ 100% {fov}"};

  Lens lens{};
  lens.fov = 180.0f;
  const char* property{nullptr};
  REQUIRE_FALSE(ValidatePrism(lens, &property, &native));
  REQUIRE(property);
  CHECK(native.GetPath() == property);
  CHECK(native.violation.GetMessage() == kText);
  CHECK(native.violation.GetMessageKey() == "lens.fov");

  char output[prism::kValidationMessageCapacity]{};
  native.violation.Format(output, sizeof(output));
  CHECK(std::string_view{output} == kText);
  CHECK(native.violation.Format(output, 2) == 0);
  CHECK(output[0] == '\0');

  native.violation.FormatDefault(output, sizeof(output));
  CHECK(std::string_view{output} == "expected a maximum of 179, got 180");

  {
    std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
    const std::string json{std::istreambuf_iterator<char>{input}, {}};
    const prism::schema::Source sources[]{{"value_fixture", json}};
    prism::schema::Registry registry{};
    std::string error{};
    REQUIRE(registry.Load(sources, error));

    const auto* type{registry.FindType("prism_test.values.Lens")};
    REQUIRE(type);

    const prism::schema::ValueCodec codec{};
    prism::schema::Value value{};
    REQUIRE_FALSE(codec.Parse(*type, R"({"fov":180})", value, error, &dynamic));
    CHECK(dynamic.GetPath() == native.GetPath());
    CHECK(dynamic.violation.GetMessage() == kText);
    CHECK(dynamic.violation.GetMessageKey() == "lens.fov");
    CHECK(dynamic.violation.rule == ValidationRule::Maximum);
    CHECK(dynamic.violation.actual == native.violation.actual);
    CHECK(dynamic.violation.bound == native.violation.bound);
    CHECK(error.find(kText) != std::string::npos);

    REQUIRE(codec.GenerateDefault(*type, value, error));
    std::vector<std::uint8_t> bytes{};
    REQUIRE(codec.Serialize(*type, value, bytes, error));
    REQUIRE(bytes.size() == 12);

    bytes[0] = bytes[1] = bytes[2] = bytes[3] = 0;
    REQUIRE_FALSE(codec.Deserialize(*type, bytes, value, error, &dynamic));
    CHECK(dynamic.violation.rule == ValidationRule::Minimum);
    CHECK(dynamic.violation.GetMessage() == kText);

    lens.fov = std::numeric_limits<float>::infinity();
    REQUIRE_FALSE(ValidatePrism(lens, native));
    CHECK(native.violation.GetMessage().empty());
    CHECK(native.violation.GetMessageKey().empty());
    native.violation.Format(output, sizeof(output));
    CHECK(std::string_view{output}.starts_with("expected a finite value"));

    lens.fov = 45.0f;
    lens.far_plane = lens.near_plane;
    REQUIRE_FALSE(ValidatePrism(lens, native));
    REQUIRE_FALSE(
        codec.Parse(*type, R"({"far_plane":1})", value, error, &dynamic));
    CHECK(native.violation.rule == ValidationRule::GreaterThan);
    CHECK(native.violation.GetMessage() == dynamic.violation.GetMessage());
    CHECK(std::string_view{dynamic.violation.related_property} == "near_plane");
  }

  CHECK(dynamic.violation.GetMessageKey() == "lens.far");
  CHECK(dynamic.violation.GetMessage() == "Move the far plane back.");

  REQUIRE(ValidatePrism(Lens{}, native));
  CHECK(native.violation.GetMessage().empty());
  CHECK(native.violation.GetMessageKey().empty());
}

TEST_CASE(
    "Native and dynamic equality checks preserve the same diagnostics",
    "[prism][validation]") {
  using prism::ValidationRule;
  prism_test::values::LiteralRules rules{};
  REQUIRE(ValidatePrism(rules));

  std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
  REQUIRE(input);
  const std::string json{std::istreambuf_iterator<char>{input}, {}};
  const prism::schema::Source sources[]{{"value_fixture", json}};
  prism::schema::Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));
  const auto* type{registry.FindType("prism_test.values.LiteralRules")};
  REQUIRE(type);

  const prism::schema::ValueCodec codec{};
  prism::schema::Value value{};
  REQUIRE(codec.GenerateDefault(*type, value, error));
  prism::ValidationDiagnostic native{};
  prism::ValidationDiagnostic dynamic{};
  const auto compare{[&](std::string_view text, ValidationRule rule) {
    REQUIRE_FALSE(ValidatePrism(rules, native));
    REQUIRE_FALSE(codec.Parse(*type, text, value, error, &dynamic));
    CHECK(native.violation.rule == rule);
    CHECK(dynamic.violation.rule == rule);
    CHECK(dynamic.GetPath() == native.GetPath());
    CHECK(dynamic.violation.actual == native.violation.actual);
    CHECK(dynamic.violation.bound == native.violation.bound);
    CHECK(
        dynamic.violation.GetMessageKey() == native.violation.GetMessageKey());
  }};

  SECTION("full-width equality") {
    --rules.tag;
    compare(R"({"tag":18446744073709551614})", ValidationRule::Equal);
    CHECK(
        std::get<std::uint64_t>(dynamic.violation.bound) ==
        std::numeric_limits<std::uint64_t>::max());
  }

  SECTION("both signs of zero compare equal") {
    rules.offset = -0.0f;
    REQUIRE(ValidatePrism(rules));
    REQUIRE(codec.Parse(*type, R"({"offset":-0.0})", value, error));
    rules.offset = 1.0f;
    compare(R"({"offset":1})", ValidationRule::Equal);
    rules.offset = 0;
    rules.scale = -0.0f;
    compare(R"({"scale":-0.0})", ValidationRule::NotEqual);
  }

  SECTION("each exclusion owns its message") {
    rules.code = -128;
    compare(R"({"code":-128})", ValidationRule::NotEqual);
    CHECK(native.violation.GetMessageKey() == "code.reserved");
    rules.code = 0;
    compare(R"({"code":0})", ValidationRule::NotEqual);
    CHECK(native.violation.GetMessageKey() == "code.missing");

    char text[prism::kValidationMessageCapacity]{};
    native.violation.FormatDefault(text, sizeof(text));
    CHECK(std::string_view{text} == "expected a value other than 0, got 0");
  }

  SECTION("NaN cannot satisfy a numeric exclusion") {
    rules.scale = std::numeric_limits<float>::quiet_NaN();
    REQUIRE_FALSE(ValidatePrism(rules, native));
    CHECK(native.violation.rule == ValidationRule::NotEqual);

    auto& scale{std::get<prism::schema::Value::Object>(value.data).at("scale")};
    scale.data = prism::PrimitiveValue{rules.scale};
    std::vector<std::uint8_t> bytes{};
    REQUIRE_FALSE(codec.Serialize(*type, value, bytes, error, &dynamic));
    CHECK(dynamic.violation.rule == ValidationRule::NotEqual);
    CHECK(dynamic.GetPath() == native.GetPath());
    CHECK(bytes.empty());
  }
}

TEST_CASE(
    "Numeric exclusions apply to each item component", "[prism][validation]") {
  prism_test::generated::ItemEquality values{};
  values.scales[0] = comet::math::Vec3{1.0f};
  values.scales[1] = comet::math::Vec3{-1.0f};
  REQUIRE(ValidatePrism(values));

  values.scales[1].z = 0;
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE_FALSE(ValidatePrism(values, diagnostic));
  CHECK(
      diagnostic.GetPath() == "prism_test.generated.ItemEquality.scales[1].z");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::NotEqual);
}

TEST_CASE(
    "Generated @when guards agree with dynamic validation",
    "[prism][validation]") {
  using namespace prism_test::values;
  using prism::ValidationRule;
  using namespace prism::schema;
  std::ifstream input{PRISM_VALUE_SCHEMA_PATH, std::ios::binary};
  REQUIRE(input);
  const std::string json{std::istreambuf_iterator<char>{input}, {}};
  const Source sources[]{{"value_fixture", json}};
  Registry registry{};
  std::string error{};
  REQUIRE(registry.Load(sources, error));
  const auto* type{registry.FindType("prism_test.values.GuardedMotor")};
  REQUIRE(type);
  const ValueCodec codec{};
  Value value{};
  GuardedMotor motor{};
  prism::ValidationDiagnostic diagnostic{};

  const auto missing{[](const char*) { return false; }};
  REQUIRE(ValidatePrism(motor));
  REQUIRE(ValidatePrismPresence(motor, missing, {}));
  REQUIRE(codec.Parse(*type, "{}", value, error));

  motor.mode = Mode::Reverse;
  CHECK_FALSE(ValidatePrismPresence(motor, missing, {nullptr, &diagnostic}));
  CHECK(diagnostic.violation.GetMessageKey() == "motor.required");
  CHECK_FALSE(
      codec.Parse(*type, R"({"gear":"reverse"})", value, error, &diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "motor.required");
  CHECK(diagnostic.GetPath() == "prism_test.values.GuardedMotor.speed");

  const auto present{[](std::string_view key) { return key == "rpm"; }};
  REQUIRE(ValidatePrismPresence(motor, present, {}));
  CHECK_FALSE(ValidatePrism(motor, diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "motor.positive");
  CHECK_FALSE(codec.Parse(
      *type, R"({"gear":"reverse","rpm":0})", value, error, &diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "motor.positive");

  motor.speed = motor.limit;
  CHECK_FALSE(ValidatePrism(motor, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::LessThan);
  CHECK_FALSE(codec.Parse(
      *type, R"({"gear":"reverse","rpm":10})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::LessThan);

  motor.paused = true;
  REQUIRE(ValidatePrism(motor));
  REQUIRE(ValidatePrismPresence(motor, missing, {}));
  REQUIRE(
      codec.Parse(*type, R"({"gear":"reverse","paused":true})", value, error));

  motor = {};
  motor.options = kSwitchFlagBitsActive;
  CHECK_FALSE(ValidatePrism(motor));
  REQUIRE(
      codec.Parse(*type, R"({"options":["Active"],"rpm":3})", value, error));

  std::vector<std::uint8_t> bytes{};
  REQUIRE(codec.Serialize(*type, value, bytes, error));
  REQUIRE(codec.Deserialize(*type, bytes, value, error));
  bytes[0] = 0;
  CHECK_FALSE(codec.Deserialize(*type, bytes, value, error, &diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "motor.positive");

  std::get<Value::Object>(value.data).at("speed").data =
      prism::PrimitiveValue{std::uint64_t{0}};
  CHECK_FALSE(codec.Serialize(*type, value, bytes, error, &diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "motor.positive");
}

TEST_CASE(
    "Generated guards cover native lengths and components",
    "[prism][validation]") {
  using namespace comet;
  using prism::ValidationRule;
  prism_test::generated::GuardedPacket packet{};
  packet.name = TString{COMET_TCHAR("ab")};
  packet.ids = Array<u16>{&memory::GetDefaultAllocator()};
  packet.ids.Resize(3);
  packet.color = math::Vec3{1, -1, 0};
  REQUIRE(ValidatePrism(packet));

  prism::ValidationDiagnostic diagnostic{};
  packet.active = true;
  CHECK_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
  packet.name = TString{COMET_TCHAR("\U0001f600")};
  CHECK_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);

  packet.name = TString{COMET_TCHAR("\u00e9")};
  CHECK_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 6);

  packet.ids.Resize(2);
  CHECK_FALSE(ValidatePrism(packet, diagnostic));
  CHECK(diagnostic.GetPath() == "prism_test.generated.GuardedPacket.color.y");
  packet.color.y = 0;
  REQUIRE(ValidatePrism(packet));
}
