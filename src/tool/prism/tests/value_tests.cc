// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "prism/compiler.h"
#include "prism/generator/schema_generator.h"
#include "prism/schema/json.h"
#include "prism/schema/value.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <limits>
#include <nlohmann/json.hpp>
#include <sstream>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

namespace {
using namespace prism::schema;
using Bytes = std::vector<std::uint8_t>;

struct Fixture {
  Registry registry{};
  ValueCodec codec{};
  std::string error{};

  Fixture() {
    const auto result{prism::Compile(R"(
      namespace game;
      @sized extern type List<T>;
      @sized extern type Fixed<T, u64 N>;
      @sized extern type Label;
      @sized extern type Tagged<T>;
      extern type Marker;
      struct TaggedPath {
        @max_length(5) @max_length_bytes(6) property Tagged<Marker> path;
      }
      struct BadTag { property Tagged<u32> path; }
      @components(f32, w, x) extern type Pair;
      struct Tint { @finite @min(0) @message("Use nonnegative channels.") property Pair color; }
      extern type Id { constructor(u32); }
      extern const u32 Limit;
      struct Delivery {
        @max_length(5) @when(mode == 1) @nonempty property Label label;
        @when(mode == 1) @nonempty property List<u8> ids;
        @when(mode == 1) @required property u8 count = 0;
        property u8 mode = 0;
      }
      struct Window {
        @less_than(end) property u64 start = 1;
        @greater_equal(start) property u64 end = 2;
        @when(mode == 2) @positive property f32 amount = 0;
        property u8 mode = 1;
      }
      struct Options {
        @alias("active") @required property bool enabled = true;
        @required @alias("start") @less_than(end) property u32 begin;
        @alias("stop") property u32 end = 5;
      }
      struct Settings { property Options options; }
      struct Player {
        property bool visible = true;
        property List<Fixed<Item, 2>> slots;
        property Label name;
      }
      struct Item {
        property s16 quantity = -2;
        @finite @range(0, 1) property f32 weight = 1.0;
      }
      struct Native {
        property Id id = Id(4);
        @max(5) property u32 limit = Limit;
      }
      struct PacketRow {
        property u16 code = 7;
        property Label label;
      }

      struct Packet {
        @max_length(2)
        @max_length_bytes(5) @message("Name too large.", "name.bytes")
        property Label name;

        @max_length(2) @max_length_bytes(12) property List<PacketRow> rows;
        @max_length_bytes(4) property Fixed<u16, 2> fixed;
      }
      struct LengthGuard {
        @when(active) @max_length(1) property List<u16> ids;
        property bool active;
      }
      struct Guarded {
        @when(active) @max_length(1)
        @when(active) @max_length_bytes(3)
        property Label name;

        @when(active) @max_length_bytes(12)
        property List<List<u16>> rows;

        @when(active) @min(0) property Pair color;
        property bool active;
      }
      struct ItemLimits {
        property List<@nonempty @max_length_bytes(2) List<
          @range(1, 10) @message("Invalid score.", "score.limit") u8
        >> rows;
        property Fixed<@finite @min(0) Pair, 2> colors;
        property List<@max_length(1) @max_length_bytes(3) Label> names;
      }
      struct FixedScores { property Fixed<@positive u8, 2> scores; }
      struct Slots {
        property List<@nonzero @not_equal(u8_max) @message("Reserved slot.") u8> ids;
      }
      struct Manifest {
        @max_length(8) @max_length_bytes(9) property Label path;
        @max_length_bytes(0) property Label reserved;
        @max_length_bytes(25) property List<List<Label>> groups;
      }
      struct Required {
        @nonempty @message("Enter a name.") @max_length(2) @max_length_bytes(2) property Label name;
        @nonempty @max_length(1) property List<Item> items;
      }
      struct Cone {
        @exclusive_max(half_pi) property f32 angle;
        @range(pi, two_pi) property f64 sweep = 4;
      }
      struct OpenInterval {
        @negative property s32 offset = -1;
        @positive @exclusive_max(2) property f32 amount = 1;
        @exclusive_min(18446744073709551614) property u64 id = 18446744073709551615;
      }
      struct Bounds {
        @max(-9223372036854775807) property s64 low = -9223372036854775808;
        @min(18446744073709551614) property u64 high = 18446744073709551615;
      }
    )")};
    REQUIRE(result.Succeeded());

    std::ostringstream stream{};
    REQUIRE(prism::SchemaGenerator{}.Generate(result.model, {}, stream, error));

    const auto json{stream.str()};
    const Source sources[]{{"game", json}};
    const bool loaded{registry.Load(sources, error)};
    INFO(error);
    REQUIRE(loaded);

    codec.layouts["game.List"] = Container::Array;
    codec.layouts["game.Fixed"] = Container::FixedArray;
    codec.layouts["game.Label"] = Container::Utf8;
  }
};

TEST_CASE_METHOD(
    Fixture, "A tagged string stores only text and needs no marker codec",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.TaggedPath")};
  constexpr auto* kJson{R"({"path":"caf\u00e9!"})"};
  Value value{};
  codec.layouts["game.Tagged"] = Container::Utf8;
  CHECK_FALSE(codec.Parse(type, kJson, value, error));

  codec.layouts["game.Tagged"] = Container::TaggedUtf8;
  REQUIRE(codec.Parse(type, kJson, value, error));
  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  const Bytes expected{6, 0, 0, 0, 0, 0, 0, 0, 'c', 'a', 'f', 0xc3, 0xa9, '!'};
  CHECK(bytes == expected);

  Value decoded{};
  REQUIRE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(decoded == value);
  bytes.pop_back();
  CHECK_FALSE(codec.Deserialize(type, bytes, decoded, error));

  CHECK_FALSE(codec.Parse(type, R"({"path":"abcdef"})", value, error));
  CHECK_FALSE(codec.Parse(type, R"({"path":"caf\u00e9\u00e9"})", value, error));
  const auto& bad_tag{*registry.FindType("game.BadTag")};
  CHECK_FALSE(codec.Parse(bad_tag, kJson, value, error));
  CHECK(error.find("incompatible layout") != std::string::npos);
}

TEST_CASE_METHOD(
    Fixture, "JSON integers use their value and the declared Prism width",
    "[prism][value]") {
  Value value{};
  const auto& u8{*registry.FindType("u8")};
  const auto& s8{*registry.FindType("s8")};
  const auto& f32{*registry.FindType("f32")};
  const auto& f64{*registry.FindType("f64")};

  // JSON created directly by a tool may store positive numbers as signed.
  const nlohmann::json positive = 127;
  REQUIRE_FALSE(positive.is_number_unsigned());
  REQUIRE(ParseJsonValue(codec, s8, positive, value, error));
  CHECK(
      std::get<prism::PrimitiveValue>(value.data) ==
      prism::PrimitiveValue{std::int64_t{127}});

  REQUIRE(ParseJsonValue(codec, u8, positive, value, error));
  CHECK(
      std::get<prism::PrimitiveValue>(value.data) ==
      prism::PrimitiveValue{std::uint64_t{127}});

  CHECK_FALSE(codec.Parse(s8, "128", value, error));
  CHECK_FALSE(codec.Parse(u8, "-1", value, error));

  CHECK(codec.Parse(f32, "16777216", value, error));
  CHECK_FALSE(codec.Parse(f32, "16777217", value, error));
  CHECK_FALSE(codec.Parse(f32, "-16777217", value, error));
  CHECK_FALSE(codec.Parse(f64, "9007199254740993", value, error));
  CHECK_FALSE(codec.Parse(f32, "1e40", value, error));
  CHECK_FALSE(codec.Parse(u8, "true", value, error));
}

TEST_CASE_METHOD(
    Fixture,
    "Narrowing to f32 preserves subnormals and rejects underflow to zero",
    "[prism][value]") {
  const auto& type{*registry.FindType("f32")};
  Value value{};

  CHECK(codec.Parse(type, "-0.0", value, error));
  REQUIRE(codec.Parse(type, "1e-40", value, error));
  const auto number{
      std::get<float>(std::get<prism::PrimitiveValue>(value.data))};
  CHECK(number > 0);
  CHECK(number < std::numeric_limits<float>::min());

  CHECK_FALSE(codec.Parse(type, "1e-50", value, error));
  CHECK_FALSE(codec.Parse(type, "-1e-50", value, error));
}

TEST_CASE_METHOD(
    Fixture, "Value limits apply independently to JSON and populated defaults",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.Item")};
  Value value{};

  // The object and its two numbers count. Property names do not.
  codec.max_values = 3;
  constexpr auto kItem{R"({"quantity":1,"weight":0.5})"};
  CHECK(codec.Parse(type, kItem, value, error));

  codec.max_values = 2;
  CHECK_FALSE(codec.Parse(type, kItem, value, error));
  CHECK(error == "game.Item: value limit exceeded");

  // Parsing an empty object fits, but supplying both defaults exceeds the
  // limit.
  CHECK_FALSE(codec.Parse(type, "{}", value, error));
  CHECK(error == "game.Item.weight: value limit exceeded");
}

TEST_CASE_METHOD(
    Fixture, "Binary text accepts only shortest-form UTF-8 Unicode scalars",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.Label")};
  Value value{};

  // DEL, U+0080, U+0800, U+D7FF, U+E000, U+10000 and U+10FFFF.
  value.data = std::string{
      "\x7f\xc2\x80\xe0\xa0\x80\xed\x9f\xbf\xee\x80\x80"
      "\xf0\x90\x80\x80\xf4\x8f\xbf\xbf"};

  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));

  Value decoded{};
  REQUIRE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(decoded == value);

  for (const std::string_view invalid :
       {"\xc0\xaf", "\xe0\x9f\xbf", "\xf0\x8f\xbf\xbf",  // Overlong.
        "\xed\xa0\x80", "\xed\xbf\xbf",                  // Surrogates.
        "\xf4\x90\x80\x80", "\xf5\x80\x80\x80",          // Above U+10FFFF.
        "\x80", "\xc2\x41", "\xe2\x82"}) {  // Bad or missing bytes.
    value.data = std::string{invalid};
    CHECK_FALSE(codec.Serialize(type, value, bytes, error));

    Bytes wire(sizeof(std::uint64_t), 0);
    wire.front() = static_cast<std::uint8_t>(invalid.size());
    wire.insert(wire.end(), invalid.begin(), invalid.end());
    CHECK_FALSE(codec.Deserialize(type, wire, decoded, error));
  }
}

TEST_CASE_METHOD(
    Fixture, "Authored keys govern JSON presence only", "[prism][value]") {
  const auto& type{*registry.FindType("game.Settings")};
  Value value{};
  REQUIRE(codec.GenerateDefault(type, value, error));
  REQUIRE(codec.Parse(type, "{}", value, error));
  REQUIRE(codec.Parse(
      type, R"({"options":{"active":false,"start":0}})", value, error));

  const auto saved{value};
  CHECK_FALSE(codec.Parse(type, R"({"options":{"start":0}})", value, error));
  CHECK(error.find("missing required field active") != std::string::npos);

  for (const auto* invalid :
       {R"({"options":{"active":true}})",
        R"({"options":{"enabled":false,"start":0}})",
        R"({"options":{"active":true,"enabled":false,"start":0}})",
        R"({"options":{"active":null,"start":0}})",
        R"({"options":{"active":true,"start":4,"stop":4}})"}) {
    CAPTURE(invalid);
    CHECK_FALSE(codec.Parse(type, invalid, value, error));
    CHECK(value == saved);
  }
}

TEST_CASE_METHOD(
    Fixture, "Native string capacity is measured in UTF-8 bytes",
    "[prism][value]") {
  const auto& player{*registry.FindType("game.Player")};
  codec.layouts["game.Label"] = BoundedUtf8{2};
  Value value{};
  REQUIRE(codec.Parse(player, R"({"name":"\u00e9"})", value, error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(player, value, bytes, error));

  Value decoded{};
  REQUIRE(codec.Deserialize(player, bytes, decoded, error));

  codec.layouts["game.Label"] = BoundedUtf8{1};
  CHECK_FALSE(codec.Parse(player, R"({"name":"\u00e9"})", decoded, error));
  CHECK_FALSE(codec.Deserialize(player, bytes, decoded, error));
  CHECK_FALSE(codec.Serialize(player, value, bytes, error));
}

TEST_CASE_METHOD(
    Fixture, "Dynamic values use schema order and Comet wire widths",
    "[prism][value]") {
  const auto& player{*registry.FindType("game.Player")};
  Value value{};
  REQUIRE(codec.Parse(
      player, R"({"name":"\u00e9","slots":[[{},{"weight":0.5}]]})", value,
      error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(player, value, bytes, error));
  const Bytes expected{1, 1, 0,    0,    0,    0,    0, 0,    0,   0xfe, 0xff,
                       0, 0, 0x80, 0x3f, 0xfe, 0xff, 0, 0,    0,   0x3f, 2,
                       0, 0, 0,    0,    0,    0,    0, 0xc3, 0xa9};
  CHECK(bytes == expected);

  Value decoded{};
  REQUIRE(codec.Deserialize(player, bytes, decoded, error));
  CHECK(decoded == value);

  const auto& bounds{*registry.FindType("game.Bounds")};
  REQUIRE(codec.GenerateDefault(bounds, value, error));
  REQUIRE(codec.Serialize(bounds, value, bytes, error));
  REQUIRE(bytes.size() == 16);
  CHECK(bytes[7] == 0x80);
  CHECK(bytes[15] == 0xff);
  REQUIRE(codec.Deserialize(bounds, bytes, decoded, error));
  CHECK(decoded == value);
}

TEST_CASE_METHOD(
    Fixture, "External layouts and symbolic defaults are explicit",
    "[prism][value]") {
  const auto& native{*registry.FindType("game.Native")};
  Value value{};
  CHECK_FALSE(codec.GenerateDefault(native, value, error));
  CHECK_FALSE(codec.Parse(native, R"({"id":4,"limit":5})", value, error));

  codec.layouts["game.Id"] = prism::PrimitiveType::kU32;
  codec.resolve_default = [](const Property& property) -> Value {
    if (const auto* ctor{std::get_if<Constructor>(&property.default_value)}) {
      return {ctor->arguments.at(0)};
    }
    REQUIRE(
        std::get<const Constant*>(property.default_value)->name ==
        "game.Limit");
    return {prism::PrimitiveValue{std::uint64_t{5}}};
  };
  REQUIRE(codec.GenerateDefault(native, value, error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(native, value, bytes, error));
  CHECK(bytes == Bytes{4, 0, 0, 0, 5, 0, 0, 0});

  codec.resolve_default = {};
  Value decoded{};
  REQUIRE(codec.Deserialize(native, bytes, decoded, error));
  CHECK(decoded == value);
}

TEST_CASE_METHOD(
    Fixture, "Dynamic serialization rejects malformed input atomically",
    "[prism][value]") {
  const auto& player{*registry.FindType("game.Player")};
  const Value original{std::string{"preserved"}};
  auto value{original};

  for (const auto* json :
       {R"({"other":1})", R"({"visible":1})",
        R"({"visible":false,"visible":true})", R"({"slots":[[]]})",
        R"({"slots":[[{},{"quantity":32768}]]})", R"({"name":null})"}) {
    CHECK_FALSE(codec.Parse(player, json, value, error));
    CHECK(value == original);
  }

  CHECK_FALSE(
      codec.Parse(player, R"({"slots":[[{},{"weight":"x"}]]})", value, error));
  CHECK(error.find("game.Player.slots[0][1].weight") != std::string::npos);

  Bytes bytes(17, 0);
  bytes[0] = 2;
  CHECK_FALSE(codec.Deserialize(player, bytes, value, error));

  bytes[0] = 0;
  bytes[8] = 0xff;
  CHECK_FALSE(codec.Deserialize(player, bytes, value, error));

  bytes[8] = 0;
  bytes.push_back(0xff);
  CHECK_FALSE(codec.Deserialize(player, bytes, value, error));

  bytes[9] = 1;
  CHECK_FALSE(codec.Deserialize(player, bytes, value, error));

  bytes.pop_back();
  CHECK_FALSE(codec.Deserialize(player, bytes, value, error));
  CHECK(value == original);

  const auto& item{*registry.FindType("game.Item")};
  Value edited{};
  REQUIRE(codec.GenerateDefault(item, edited, error));
  std::get<Value::Object>(edited.data)["quantity"].data =
      prism::PrimitiveValue{std::int64_t{32768}};
  const auto before{bytes};
  prism::ValidationDiagnostic diagnostic{};
  CHECK_FALSE(codec.Serialize(item, edited, bytes, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::None);
  CHECK(bytes == before);

  codec.max_depth = 1;
  CHECK_FALSE(codec.Parse(player, R"({"slots":[[{},{}]]})", value, error));

  codec.max_values = 2;
  CHECK_FALSE(codec.GenerateDefault(player, value, error));
  CHECK_FALSE(
      codec.Parse(player, R"({"visible":true,"slots":[]})", value, error));

  codec.max_bytes = 1;
  CHECK_FALSE(codec.Deserialize(player, bytes, value, error));
  CHECK(value == original);
}

TEST_CASE_METHOD(
    Fixture, "Schema lengths distinguish code points, elements and bytes",
    "[prism][value][constraints]") {
  using prism::ValidationRule;
  const auto& packet{*registry.FindType("game.Packet")};
  prism::ValidationDiagnostic diagnostic{};
  Value value{};
  REQUIRE(codec.Parse(
      packet, R"({"name":"a\ud83d\ude00","rows":[{"label":"\u00e9"}]})", value,
      error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(packet, value, bytes, error));
  REQUIRE(bytes.size() == 8 + 5 + 8 + 12 + 4);
  Value decoded{};
  REQUIRE(codec.Deserialize(packet, bytes, decoded, error));
  CHECK(decoded == value);

  auto edited{value};
  auto& fields{std::get<Value::Object>(edited.data)};
  auto& rows{std::get<Value::Array>(fields.at("rows").data)};
  std::get<Value::Object>(rows.front().data).at("label").data =
      std::string{"abc"};
  Bytes output{42};
  CHECK_FALSE(codec.Serialize(packet, edited, output, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 13);
  CHECK(output == Bytes{42});

  // Increase the nested text from two to three bytes.
  constexpr auto kLabelOffset{8 + 5 + 8 + 2};
  bytes[kLabelOffset] = 3;
  bytes.insert(bytes.begin() + kLabelOffset + 8 + 2, 'a');
  CHECK_FALSE(codec.Deserialize(packet, bytes, decoded, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Packet.rows");
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 13);
  CHECK(decoded == value);

  CHECK_FALSE(codec.Parse(
      packet, R"({"rows":[{"label":"abc"}]})", decoded, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Packet.rows");
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 13);

  CHECK_FALSE(codec.Parse(
      packet, R"({"name":"\u65e5\u65e5"})", decoded, error, &diagnostic));
  CHECK(diagnostic.violation.GetMessageKey() == "name.bytes");

  CHECK_FALSE(
      codec.Parse(packet, R"({"name":"abc"})", decoded, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
}

TEST_CASE_METHOD(
    Fixture, "Excluded array items fail before publishing decoded values",
    "[prism][value][constraints]") {
  const auto& type{*registry.FindType("game.Slots")};
  Value value{};
  REQUIRE(codec.Parse(type, R"({"ids":[1,254]})", value, error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  REQUIRE(bytes.size() == sizeof(std::uint64_t) + 2);

  auto decoded{value};
  prism::ValidationDiagnostic diagnostic{};
  bytes.back() = 255;
  REQUIRE_FALSE(codec.Deserialize(type, bytes, decoded, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Slots.ids[1]");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::NotEqual);
  CHECK(diagnostic.violation.GetMessage() == "Reserved slot.");
  CHECK(decoded == value);

  bytes.back() = 0;
  REQUIRE_FALSE(codec.Deserialize(type, bytes, decoded, error, &diagnostic));
  CHECK(diagnostic.violation.GetMessage().empty());
  CHECK(decoded == value);
}

TEST_CASE_METHOD(
    Fixture,
    "Dynamic guards retain measurements until forward triggers resolve",
    "[prism][value][constraints]") {
  using prism::ValidationRule;
  codec.layouts["game.Pair"] = ScalarTuple{prism::PrimitiveType::kF32, 2};
  const auto& type{*registry.FindType("game.Guarded")};
  const auto& limited{*registry.FindType("game.LengthGuard")};
  Value value{};
  prism::ValidationDiagnostic diagnostic{};

  CHECK_FALSE(codec.Parse(
      limited, R"({"ids":[1,2],"active":true})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);

  REQUIRE(codec.Parse(
      type, R"({"name":"large","color":[-1,2],"rows":[[1,2,3]]})", value,
      error));
  CHECK_FALSE(codec.Parse(
      type, R"({"name":"ab","active":true})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);
  CHECK_FALSE(codec.Parse(
      type, R"({"name":"\ud83d\ude00","active":true})", value, error,
      &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  CHECK_FALSE(codec.Parse(
      type, R"({"color":[0,-1],"active":true})", value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Guarded.color.x");

  // The inner count occupies eight bytes. The outer count is excluded.
  REQUIRE(codec.Parse(
      type, R"({"active":true,"name":"\u00e9","rows":[[1,2]]})", value, error));
  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  REQUIRE(codec.Deserialize(type, bytes, value, error));
  CHECK_FALSE(codec.Parse(
      type, R"({"active":true,"rows":[[1,2,3]]})", value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Guarded.rows");
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 14);

  REQUIRE(codec.Parse(type, R"({"rows":[[1,2,3]]})", value, error));
  REQUIRE(codec.Serialize(type, value, bytes, error));
  bytes.back() = 1;
  CHECK_FALSE(codec.Deserialize(type, bytes, value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  std::get<Value::Object>(value.data).at("active").data =
      prism::PrimitiveValue{true};
  CHECK_FALSE(codec.Serialize(type, value, bytes, error, &diagnostic));
  CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
}

TEST_CASE_METHOD(
    Fixture, "Schema item constraints apply on every codec path",
    "[prism][value][constraints]") {
  using prism::ValidationRule;
  codec.layouts["game.Pair"] = ScalarTuple{prism::PrimitiveType::kF32, 2};
  const auto& type{*registry.FindType("game.ItemLimits")};
  Value value{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(codec.Parse(
      type, R"({"rows":[[1],[1,10]],"names":["\u00e9"]})", value, error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  Value decoded{};
  REQUIRE(codec.Deserialize(type, bytes, decoded, error));
  REQUIRE(decoded == value);

  SECTION("the same element fails on JSON, binary input and binary output") {
    const auto check_score{[&]() {
      CHECK(diagnostic.GetPath() == "game.ItemLimits.rows[1][1]");
      CHECK(diagnostic.violation.rule == ValidationRule::Maximum);
      CHECK(diagnostic.violation.GetMessageKey() == "score.limit");
      CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 11);
    }};
    REQUIRE_FALSE(codec.Parse(
        type, R"({"rows":[[1],[1,11]]})", decoded, error, &diagnostic));
    check_score();

    // Three u64 counts precede the last of the three scores.
    auto invalid{bytes};
    invalid.at(3 * sizeof(std::uint64_t) + 2) = 11;
    REQUIRE_FALSE(
        codec.Deserialize(type, invalid, decoded, error, &diagnostic));
    check_score();
    REQUIRE(decoded == value);

    auto& rows{std::get<Value::Object>(decoded.data).at("rows")};
    auto& row{std::get<Value::Array>(rows.data).at(1)};
    std::get<Value::Array>(row.data).at(1).data =
        prism::PrimitiveValue{std::uint64_t{11}};
    auto output{bytes};
    REQUIRE_FALSE(codec.Serialize(type, decoded, output, error, &diagnostic));
    check_score();
    CHECK(output == bytes);
  }

  SECTION("container and item constraints stay separate") {
    REQUIRE_FALSE(
        codec.Parse(type, R"({"rows":[[1],[]]})", decoded, error, &diagnostic));
    CHECK(diagnostic.GetPath() == "game.ItemLimits.rows[1]");
    CHECK(diagnostic.violation.rule == ValidationRule::Nonempty);

    REQUIRE_FALSE(codec.Parse(
        type, R"({"rows":[[1],[1,2,3]]})", decoded, error, &diagnostic));
    CHECK(diagnostic.GetPath() == "game.ItemLimits.rows[1]");
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);

    REQUIRE_FALSE(codec.Parse(
        type, R"({"colors":[[1,2],[0,-1]]})", decoded, error, &diagnostic));
    CHECK(diagnostic.GetPath() == "game.ItemLimits.colors[1].x");
    CHECK(diagnostic.violation.rule == ValidationRule::Minimum);

    REQUIRE_FALSE(codec.Parse(
        type, R"({"names":["a","ab"]})", decoded, error, &diagnostic));
    CHECK(diagnostic.GetPath() == "game.ItemLimits.names[1]");
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLength);

    REQUIRE_FALSE(codec.Parse(
        type, R"({"names":["\ud83d\ude00"]})", decoded, error, &diagnostic));
    CHECK(diagnostic.violation.rule == ValidationRule::MaxLengthBytes);
  }

  SECTION("default elements must satisfy their own constraints") {
    const auto& fixed{*registry.FindType("game.FixedScores")};
    REQUIRE_FALSE(codec.GenerateDefault(fixed, decoded, error, &diagnostic));
    CHECK(diagnostic.GetPath() == "game.FixedScores.scores[0]");
  }
}

TEST_CASE_METHOD(
    Fixture, "Schema byte limits include nested prefixes and exclude their own",
    "[prism][value][constraints]") {
  const auto& type{*registry.FindType("game.Manifest")};
  prism::ValidationDiagnostic diagnostic{};
  Value value{};
  REQUIRE(codec.Parse(
      type, R"({"path":"caf\u00e9.txt","groups":[["caf\u00e9.txt"]]})", value,
      error));

  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  CHECK(bytes.size() == (8 + 9) + 8 + (8 + 25));
  Value decoded{};
  REQUIRE(codec.Deserialize(type, bytes, decoded, error));
  CHECK(decoded == value);

  CHECK_FALSE(codec.Parse(
      type, R"({"groups":[["caf\u00e9.txt"],[]]})", decoded, error,
      &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Manifest.groups");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::MaxLengthBytes);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 33);

  CHECK_FALSE(
      codec.Parse(type, R"({"reserved":"a"})", decoded, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Manifest.reserved");
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 0);

  CHECK_FALSE(codec.Parse(
      type, R"({"path":"cafe\u0301.txt"})", decoded, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::MaxLengthBytes);
  CHECK(decoded == value);
}

TEST_CASE_METHOD(
    Fixture, "Schema constraints apply to nested values and defaults",
    "[prism][value][constraints]") {
  const auto& required{*registry.FindType("game.Required")};
  const Value original{std::string{"preserved"}};
  auto value{original};
  prism::ValidationDiagnostic diagnostic{};
  CHECK_FALSE(codec.GenerateDefault(required, value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Nonempty);
  CHECK(diagnostic.GetPath() == "game.Required.name");
  CHECK(diagnostic.violation.GetMessage() == "Enter a name.");
  CHECK(diagnostic.violation.GetMessageKey().empty());
  CHECK(error.find("game.Required.name") != std::string::npos);

  for (const auto* json :
       {R"({"name":"A"})", R"({"name":"A","items":[]})",
        R"({"name":"A","items":[{},{}]})", R"({"name":"\u00e9a","items":[{}]})",
        R"({"name":"A","items":[{"weight":1.1}]})"}) {
    CHECK_FALSE(codec.Parse(required, json, value, error, &diagnostic));
    CHECK(value == original);
  }

  CHECK(diagnostic.GetPath() == "game.Required.items[0].weight");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Maximum);
  CHECK(std::get<float>(diagnostic.violation.actual) == 1.1f);
  CHECK(std::get<float>(diagnostic.violation.bound) == 1.0f);
  CHECK(error.find("game.Required.items[0].weight") != std::string::npos);

  REQUIRE(codec.Parse(
      required, R"({"name":"\u00e9","items":[{"weight":0}]})", value, error));

  const auto& native{*registry.FindType("game.Native")};
  codec.layouts["game.Id"] = prism::PrimitiveType::kU32;
  codec.resolve_default = [](const Property& property) -> Value {
    return {
        prism::PrimitiveValue{std::uint64_t{property.name == "id" ? 4u : 6u}}};
  };
  CHECK_FALSE(codec.GenerateDefault(native, value, error));
  CHECK(error.find("game.Native.limit") != std::string::npos);
}

TEST_CASE_METHOD(
    Fixture, "Schema bounds preserve integers and guard both binary directions",
    "[prism][value][constraints]") {
  const auto& bounds{*registry.FindType("game.Bounds")};
  Value value{};
  REQUIRE(codec.GenerateDefault(bounds, value, error));
  CHECK_FALSE(
      codec.Parse(bounds, R"({"low":-9223372036854775806})", value, error));
  CHECK_FALSE(
      codec.Parse(bounds, R"({"high":18446744073709551613})", value, error));

  const auto& item{*registry.FindType("game.Item")};
  REQUIRE(codec.GenerateDefault(item, value, error));
  auto edited{value};
  std::get<Value::Object>(edited.data)["weight"].data =
      prism::PrimitiveValue{std::numeric_limits<float>::infinity()};
  Bytes bytes{42};
  prism::ValidationDiagnostic diagnostic{};
  CHECK_FALSE(codec.Serialize(item, edited, bytes, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Finite);
  CHECK(error.find("finite") != std::string::npos);
  CHECK(bytes == Bytes{42});
  // s16 quantity followed by an f32 quiet NaN, little endian.
  const Bytes malformed{0, 0, 0, 0, 0xc0, 0x7f};
  const auto original{value};
  CHECK_FALSE(codec.Deserialize(item, malformed, value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Item.weight");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Finite);
  CHECK(error.find("game.Item.weight") != std::string::npos);
  CHECK(value == original);

  const auto& required{*registry.FindType("game.Required")};
  const Bytes oversized{3, 0, 0, 0, 0, 0, 0, 0};
  CHECK_FALSE(
      codec.Deserialize(required, oversized, value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::MaxLengthBytes);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.actual) == 3);
  CHECK(std::get<std::uint64_t>(diagnostic.violation.bound) == 2);
  CHECK(error.find("max_length") != std::string::npos);

  CHECK_FALSE(codec.Parse(item, "{", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::None);
  CHECK(diagnostic.GetPath().empty());
}

TEST_CASE_METHOD(
    Fixture, "Dynamic diagnostics follow nested array indices",
    "[prism][value][constraints]") {
  const auto& player{*registry.FindType("game.Player")};
  prism::ValidationDiagnostic diagnostic{};
  Value value{};
  CHECK_FALSE(codec.Parse(
      player, R"({"slots":[[{},{}],[{},{"weight":-0.5}]]})", value, error,
      &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Player.slots[1][1].weight");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Minimum);
  CHECK(error.find("expected a minimum of 0, got -0.5") != std::string::npos);

  const std::string prefix(300, 'x');
  diagnostic.Prepend(prefix);
  CHECK(diagnostic.truncated);
  CHECK(diagnostic.GetProperty() == "weight");

  REQUIRE(codec.Parse(player, "{}", value, error, &diagnostic));
  CHECK_FALSE(diagnostic.truncated);
  CHECK(diagnostic.GetPath().empty());
}

TEST_CASE_METHOD(
    Fixture, "Named angle bounds survive schema generation", "[prism][value]") {
  const auto& type{*registry.FindType("game.Cone")};
  Value value{};
  REQUIRE(codec.Parse(type, R"({"angle":1.57})", value, error));
  CHECK(codec.Parse(type, R"({"sweep":3.141592653589793})", value, error));
  CHECK(codec.Parse(type, R"({"sweep":6.283185307179586})", value, error));

  CHECK_FALSE(codec.Parse(type, R"({"sweep":3.14})", value, error));
  CHECK_FALSE(codec.Parse(type, R"({"sweep":6.29})", value, error));
  CHECK_FALSE(
      codec.Parse(type, R"({"angle":1.5707963267948966})", value, error));
}

TEST_CASE_METHOD(
    Fixture, "Open bounds reject equality in schema values", "[prism][value]") {
  const auto& type{*registry.FindType("game.OpenInterval")};
  Value value{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(codec.GenerateDefault(type, value, error));

  CHECK_FALSE(codec.Parse(type, R"({"amount":0})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMinimum);

  CHECK_FALSE(codec.Parse(type, R"({"amount":2})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMaximum);

  CHECK_FALSE(
      codec.Parse(type, R"({"id":18446744073709551614})", value, error));
}

TEST_CASE_METHOD(
    Fixture, "Component diagnostics follow authored names across wire order",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.Tint")};
  codec.layouts["game.Pair"] = ScalarTuple{
      prism::PrimitiveType::kF32, 2, [](std::size_t i) { return 1 - i; }};
  Value value{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(codec.Parse(type, R"({"color":[0,1]})", value, error));

  CHECK_FALSE(
      codec.Parse(type, R"({"color":[-1,1]})", value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Tint.color.w");
  CHECK(diagnostic.violation.GetMessage() == "Use nonnegative channels.");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Minimum);

  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  REQUIRE(bytes.size() == 8);

  bytes[3] = 0xff;  // -inf in the first wire component, authored as x.
  bytes[2] = 0x80;
  CHECK_FALSE(codec.Deserialize(type, bytes, value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Tint.color.x");
  CHECK(diagnostic.violation.GetMessage().empty());
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Finite);

  codec.layouts["game.Pair"] = ScalarTuple{prism::PrimitiveType::kF32, 3};
  CHECK_FALSE(codec.GenerateDefault(type, value, error));
}

TEST_CASE_METHOD(
    Fixture, "Conditional lengths and key presence read forward references",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.Delivery")};
  Value value{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(codec.Parse(type, "{}", value, error));

  CHECK_FALSE(codec.Parse(type, R"({"mode":1})", value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Delivery.label");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Nonempty);

  CHECK_FALSE(codec.Parse(
      type, R"({"mode":1,"label":"A","ids":[]})", value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Delivery.ids");

  CHECK_FALSE(codec.Parse(
      type, R"({"mode":1,"label":"A","ids":[0]})", value, error, &diagnostic));
  CHECK(error.find("expected an explicit field") != std::string::npos);

  REQUIRE(codec.Parse(
      type, R"({"mode":1,"label":"A","ids":[0],"count":0})", value, error));
  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));

  auto& fields{std::get<Value::Object>(value.data)};
  std::get<Value::Array>(fields.at("ids").data).clear();
  CHECK_FALSE(codec.Serialize(type, value, bytes, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::Nonempty);
}

TEST_CASE_METHOD(
    Fixture, "Relationships apply to JSON, edited values and binary input",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.Window")};
  Value value{};
  prism::ValidationDiagnostic diagnostic{};
  REQUIRE(codec.GenerateDefault(type, value, error));

  // Only mode 2 requires a strictly positive amount.
  CHECK(codec.Parse(type, R"({"mode":1,"amount":-1})", value, error));
  CHECK_FALSE(codec.Parse(
      type, R"({"mode":2,"amount":-1})", value, error, &diagnostic));
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMinimum);
  CHECK(codec.Parse(type, R"({"mode":2,"amount":1})", value, error));

  CHECK_FALSE(codec.Parse(type, R"({"start":2})", value, error, &diagnostic));
  CHECK(diagnostic.GetPath() == "game.Window.start");
  CHECK(diagnostic.violation.rule == prism::ValidationRule::LessThan);
  CHECK(error.find("less than end (2), got 2") != std::string::npos);

  REQUIRE(codec.Parse(
      type, R"({"start":18446744073709551614,"end":18446744073709551615})",
      value, error));
  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, error));
  REQUIRE(bytes.size() == 21);

  const auto original{value};
  bytes.back() = 2;
  CHECK_FALSE(codec.Deserialize(type, bytes, value, error, &diagnostic));
  CHECK(value == original);
  CHECK(diagnostic.violation.rule == prism::ValidationRule::ExclusiveMinimum);
  CHECK(
      error.find("expected a value greater than 0, got 0") !=
      std::string::npos);

  auto& fields{std::get<Value::Object>(value.data)};
  fields["start"] = fields.at("end");
  const auto before{bytes};
  CHECK_FALSE(codec.Serialize(type, value, bytes, error, &diagnostic));
  CHECK(bytes == before);
  CHECK(
      std::get<std::uint64_t>(diagnostic.violation.bound) ==
      std::numeric_limits<std::uint64_t>::max());
}

TEST_CASE_METHOD(
    Fixture, "Native validation can retain the standard encoding",
    "[prism][value]") {
  const auto& type{*registry.FindType("game.Label")};
  auto& native{codec.layouts.at(type.name)};
  native.validate = [](const Value& value, std::string& message) {
    if (std::get<std::string>(value.data) != "reserved") return true;
    message = "reserved label";
    return false;
  };

  Value value{};
  std::string failure{};
  REQUIRE(codec.Parse(type, R"("a")", value, failure));
  Bytes bytes{};
  REQUIRE(codec.Serialize(type, value, bytes, failure));
  CHECK(bytes == Bytes{1, 0, 0, 0, 0, 0, 0, 0, 'a'});
  CHECK_FALSE(codec.Parse(type, R"("reserved")", value, failure));
  CHECK(failure.find("reserved label") != std::string::npos);

  native = prism::PrimitiveType::kU32;
  CHECK_FALSE(codec.Parse(type, "2", value, failure));
  CHECK(
      failure.find("incompatible layout for game.Label") != std::string::npos);
}
}  // namespace
