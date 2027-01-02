// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "prism/compiler.h"
#include "prism/concatenate.h"
#include "prism/semantic/symbol_table.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

TEST_CASE("Prism concatenates string fragments into owned text", "[prism]") {
  CHECK(prism::Concatenate().empty());
  CHECK(prism::Concatenate("", std::string_view{}, "").empty());

  std::string source(256, 'x');
  const std::string_view slice{source.data(), 3};
  const auto text{prism::Concatenate(
      source, ":", slice, std::string_view{"\0!", 2}, std::to_string(42))};

  source.clear();

  REQUIRE(text.size() == 264);
  CHECK(text.substr(0, 256) == std::string(256, 'x'));
  CHECK(text.substr(256) == std::string_view{":xxx\0!42", 8});
}

TEST_CASE(
    "Prism validates record metadata independently of consumers",
    "[prism][compiler]") {
  for (const auto* source :
       {R"(@meta("a..b") struct S {})", R"(@meta("") struct S {})",
        R"(@meta("a.") struct S {})", R"(@meta(".a") struct S {})",
        R"(@meta("a.2b") struct S {})", R"(@meta("a", "x\u0000y") struct S {})",
        R"(@meta("a") @meta("a", "b") struct S {})",
        R"(@meta("a", 1) struct S {})", R"(@meta("a") enum E : u8 { A = 1; })",
        R"(struct S { @meta("a") @meta("a") property u8 n; })"}) {
    CAPTURE(source);
    CHECK_FALSE(prism::Compile(source).Succeeded());
  }
}

TEST_CASE(
    "Prism parses hexadecimal integers with the declared range",
    "[prism][compiler]") {
  const auto result{prism::Compile(R"(
    struct S {
      @range(0x0, 0xFF) property u8 byte = 0XFe;
      property s8 low = -0x80;
      property u64 high = 0xffffffffffffffff;
      property f32 decimal = 1e2;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures[0].properties};
  CHECK(std::get<std::uint64_t>(fields[0].default_value) == 254);
  CHECK(std::get<std::int64_t>(fields[1].default_value) == -128);
  CHECK(
      std::get<std::uint64_t>(fields[2].default_value) ==
      std::numeric_limits<std::uint64_t>::max());
  CHECK(std::get<float>(fields[3].default_value) == 100.0f);

  for (const auto* literal :
       {"0x", "0Xg", "0x1g", "0x1.2", "0x100", "-0x1", "0x10000000000000000"}) {
    CAPTURE(literal);
    CHECK_FALSE(
        prism::Compile(prism::Concatenate("enum E : u8 { A = ", literal, "; }"))
            .Succeeded());
  }
}

TEST_CASE("Prism rejects ambiguous or invalid enums", "[prism][compiler]") {
  for (const auto* source :
       {"enum E : f32 { A = 1; }",
        "enum E : u8 {}",
        "enum E : u8 { @reserved A = 0; }",
        "enum E : u8 { A = -1; }",
        "@flags enum E : s8 { A = 1; }",
        "@flags enum E : u8 { A = 3; }",
        "@flags enum E : u8 { A = 1; B = A | Missing; }",
        "@flags enum E : u8 { A = 1; B = A | A; }",
        "@flags enum E : u8 { A = 1; @reserved B = 2; C = 3; }",
        "@flags enum E : u8 { A = 1; @reserved B = 2; C = A | B; }",
        "enum E : u8 { A = 1; B = 2; C = A | B; }",
        "@flags struct S {}",
        "enum E : s8 { A = 128; }",
        "enum E : u8 { A = 1; B = 1; }",
        "enum E : u8 { A = 1; A = 2; }",
        R"(enum E : u8 { @alias("x") A = 1; @alias("x") B = 2; })",
        R"(enum E : u8 { @alias("A") A = 1; })",
        R"(enum E : u8 { A = 1; @alias("A") B = 2; })",
        R"(enum E : u8 { @reserved @alias("none") A = 0; B = 1; })",
        R"(enum E : u8 { @alias("B") A = 1; B = 2; })",
        "enum E : u8 { A = 1; } struct S { property E e = 1; }",
        "enum E : u8 { A = 1; } struct S { property E e = Other.A; }",
        "enum E : u8 { @reserved A = 0; B = 1; } struct S { property E e = "
        "E.A; }",
        "enum E : u8 { A = 1; } struct S { property E e; "
        "@when(e == E.B) @positive property u8 x = 1; }"}) {
    CAPTURE(source);
    CHECK_FALSE(prism::Compile(source).Succeeded());
  }
}

TEST_CASE(
    "Prism separates authoring metadata from constraints",
    "[prism][compiler]") {
  const auto result{prism::Compile(R"(
    struct Item {
      @required @min(0) @message("Too small") @alias("amount")
      property s32 count = 3;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& field{result.model.structures[0].properties[0]};
  CHECK(field.name == "count");
  CHECK(field.authoring.alias == "amount");
  CHECK(field.authoring.is_required);

  for (const auto* fields :
       {R"(@alias(key) property u32 id;)", R"(@alias("") property u32 id;)",
        R"(@alias("a.b") property u32 id;)", R"(@alias("id") property u32 id;)",
        R"(@alias("a") @alias("b") property u32 id;)",
        R"(@required(1) property u32 id;)",
        R"(@required @required property u32 id;)",
        R"(@min(0) @required @message("oops") property u32 id;)",
        R"(@alias("x") property u32 a; @alias("x") property u32 b;)",
        R"(@alias("x") property u32 a; property u32 x;)",
        R"(property u32 x; @alias("x") property u32 a;)"}) {
    CAPTURE(fields);
    CHECK_FALSE(
        prism::Compile(prism::Concatenate("struct Item {", fields, "}"))
            .Succeeded());
  }
}

TEST_CASE("Prism compiles valid structures", "[prism][compiler]") {
  const auto valid{prism::Compile(
      "// Foobar. \nstruct Foo { property f32 bar; "
      "property bool foo; } struct Empty {}")};

  REQUIRE(valid.Succeeded());
  REQUIRE(valid.model.structures.size() == 2);
  CHECK(valid.model.structures[0].name == "Foo");

  REQUIRE(valid.model.structures[0].properties.size() == 2);
  CHECK(valid.model.structures[0].properties[0].name == "bar");

  CHECK(
      std::get<prism::PrimitiveType>(
          valid.model.structures[0].properties[0].type.definition) ==
      prism::PrimitiveType::kF32);

  CHECK(
      std::get<prism::PrimitiveType>(
          valid.model.structures[0].properties[1].type.definition) ==
      prism::PrimitiveType::kBool);

  CHECK(valid.model.structures[1].properties.empty());
}

TEST_CASE("Prism semantic model owns names", "[prism][compiler]") {
  const auto owned{[] {
    char source[]{"namespace comet.game; struct Owned { property u32 value; }"};
    return prism::Compile(source);
  }()};

  REQUIRE(owned.Succeeded());
  REQUIRE(owned.model.namespace_segments.size() == 2);
  CHECK(owned.model.namespace_segments[0] == "comet");
  CHECK(owned.model.namespace_segments[1] == "game");

  REQUIRE(owned.model.structures.size() == 1);
  CHECK(owned.model.structures[0].name == "Owned");
  REQUIRE(owned.model.structures[0].properties.size() == 1);
  CHECK(owned.model.structures[0].properties[0].name == "value");
}

TEST_CASE("Prism resolves primitive types", "[prism][compiler]") {
  const auto primitives{prism::Compile(
      "struct All { property bool a; property s8 b; property s16 c; "
      "property s32 d; property s64 e; property u8 f; property u16 g; "
      "property u32 h; property u64 i; property f32 j; property f64 k; }")};

  const prism::PrimitiveType expected[]{
      prism::PrimitiveType::kBool, prism::PrimitiveType::kS8,
      prism::PrimitiveType::kS16,  prism::PrimitiveType::kS32,
      prism::PrimitiveType::kS64,  prism::PrimitiveType::kU8,
      prism::PrimitiveType::kU16,  prism::PrimitiveType::kU32,
      prism::PrimitiveType::kU64,  prism::PrimitiveType::kF32,
      prism::PrimitiveType::kF64};

  REQUIRE(primitives.Succeeded());
  REQUIRE(primitives.model.structures.size() == 1);
  REQUIRE(primitives.model.structures[0].properties.size() == 11);

  for (std::size_t i{0}; i < 11; ++i) {
    CAPTURE(i);
    CHECK(
        std::get<prism::PrimitiveType>(
            primitives.model.structures[0].properties[i].type.definition) ==
        expected[i]);
  }
}

TEST_CASE("Prism accepts empty source", "[prism][compiler]") {
  CHECK(prism::Compile("").Succeeded());
}

TEST_CASE("Prism rejects invalid source", "[prism][compiler]") {
  const char* invalid_sources[]{
      "namespace comet.; struct X {}",
      "namespace ;",
      "namespace a; namespace b;",
      "struct X { property unknown x; }",
      "struct X { property u32 x; property u32 x; }",
      "struct X {} struct X {}",
      "struct X { property u32 x }",
      "struct X {",
      "struct X {} @",
      "struct bool {}",
      "struct X { property u32 f32; }",
      "struct Valid {} struct Invalid { property unknown x; }",
      "struct X { property bool property; }",
      "struct X { property u32 x; /* unterminated",
  };

  for (const char* source : invalid_sources) {
    CAPTURE(source);
    const auto invalid{prism::Compile(source)};
    CHECK_FALSE(invalid.Succeeded());
    CHECK(invalid.model.structures.empty());
  }
}

TEST_CASE("Prism validates primitive defaults", "[prism][compiler]") {
  const auto result{prism::Compile(
      "struct Defaults { property bool enabled = true; "
      "property s8 low = -128; property u64 high = 18446744073709551615; "
      "property f32 speed = 1.25e1; property f64 offset = -.5; "
      "property u32 empty; }")};

  REQUIRE(result.Succeeded());
  REQUIRE(result.model.structures.size() == 1);

  const auto& properties{result.model.structures[0].properties};
  REQUIRE(properties.size() == 6);

  CHECK(std::get<bool>(properties[0].default_value));
  CHECK(std::get<std::int64_t>(properties[1].default_value) == -128);
  CHECK(
      std::get<std::uint64_t>(properties[2].default_value) ==
      18446744073709551615ULL);
  CHECK(std::get<float>(properties[3].default_value) == 12.5f);
  CHECK(std::get<double>(properties[4].default_value) == -0.5);
  CHECK(std::holds_alternative<std::monostate>(properties[5].default_value));
}

TEST_CASE(
    "Prism resolves Boolean defaults and constructor arguments",
    "[prism][compiler]") {
  const auto result{prism::Compile(R"(
    extern type Flags { constructor(bool, bool); }
    struct Options {
      property bool false_alarm = false;
      property Flags flags = Flags(true, false);
    }
  )")};

  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures.at(0).properties};
  CHECK_FALSE(std::get<bool>(fields.at(0).default_value));

  const auto& flags{
      std::get<prism::ConstructorDefault>(fields.at(1).default_value)};
  REQUIRE(flags.arguments.size() == 2);
  CHECK(std::get<bool>(flags.arguments[0]));
  CHECK_FALSE(std::get<bool>(flags.arguments[1]));
}

TEST_CASE("Prism rejects invalid defaults", "[prism][compiler]") {
  const char* sources[]{
      "struct X { property u8 x = 256; }",
      "struct X { property s8 x = -129; }",
      "struct X { property s16 x = 32768; }",
      "struct X { property s32 x = 2147483648; }",
      "struct X { property s64 x = -9223372036854775809; }",
      "struct X { property u16 x = 65536; }",
      "struct X { property u32 x = 4294967296; }",
      "struct X { property u64 x = 18446744073709551616; }",
      "struct X { property u32 x = -1; }",
      "struct X { property bool x = 42; }",
      "struct X { property s32 x = 1.5; }",
      "struct X { property f32 x = 1e100; }",
      "struct X { property f64 x = 1e400; }",
      "struct X { property f32 x = 1e; }",
      "struct X { property f32 x = true; }",
      "struct X { property u8 x = false; }",
      "struct X { property u8 x = ; }",
  };

  for (const char* source : sources) {
    CAPTURE(source);
    const auto result{prism::Compile(source)};
    CHECK_FALSE(result.Succeeded());
    CHECK(result.model.structures.empty());
  }
}

TEST_CASE("Prism checks numeric conversions", "[prism][compiler]") {
  using T = prism::PrimitiveType;
  CHECK(prism::CanImplicitlyConvert(T::kS16, T::kF32));
  CHECK_FALSE(prism::CanImplicitlyConvert(T::kS32, T::kF32));
  CHECK(prism::CanImplicitlyConvert(T::kU32, T::kS64));
  CHECK_FALSE(prism::CanImplicitlyConvert(T::kS8, T::kU64));
  CHECK(prism::CanImplicitlyConvert(T::kF32, T::kF64));
  CHECK_FALSE(prism::CanImplicitlyConvert(T::kF64, T::kF32));
  CHECK(prism::CanRepresentInteger(T::kF32, 16777216));
  CHECK_FALSE(prism::CanRepresentInteger(T::kF32, 16777217));
  CHECK(prism::CanRepresentInteger(T::kF32, 16777218));
  CHECK(prism::CanRepresentNegativeInteger(T::kS64, 9223372036854775808ULL));

  CHECK(prism::Compile("struct X { property f32 x = 42; }").Succeeded());

  CHECK_FALSE(
      prism::Compile("struct X { property f32 x = 16777217; }").Succeeded());

  CHECK_FALSE(
      prism::Compile("struct X { property f64 x = 9007199254740993; }")
          .Succeeded());

  CHECK(prism::Compile("struct X { property f32 x = 0.1; }").Succeeded());
}

TEST_CASE("Prism resolves declared types", "[prism][compiler]") {
  const auto result{prism::Compile(
      "struct Transform { property Position position; } "
      "struct Position { property f32 x; }")};
  REQUIRE(result.Succeeded());

  REQUIRE(result.model.structures.size() == 2);
  CHECK(result.model.structures[0].name == "Position");
  CHECK(result.model.structures[1].name == "Transform");
  REQUIRE(result.model.structures[1].properties.size() == 1);

  CHECK(
      std::get<prism::DeclaredType>(
          result.model.structures[1].properties[0].type.definition)
          .name == "Position");
}

TEST_CASE("Prism rejects invalid declared types", "[prism][compiler]") {
  const char* sources[]{
      "struct A { property Missing value; }",
      "struct A { property A value; }",
      "struct A { property B value; } struct B { property A value; }",
      "struct A { property B value; } struct B { property C value; } "
      "struct C { property A value; }",
      "struct A {} struct B { property A value = 1; }",
  };

  for (const auto* source : sources) {
    CAPTURE(source);
    const auto result{prism::Compile(source)};
    CHECK_FALSE(result.Succeeded());
    CHECK(result.model.structures.empty());
  }
}

TEST_CASE("Prism symbol table distinguishes types and constants", "[prism]") {
  prism::SymbolTable symbols{};
  CHECK(symbols.Register(prism::DeclaredType{.name = "Id"}));

  CHECK(symbols.Register(
      prism::DeclaredConstant{
          .name = "InvalidId", .type = prism::DeclaredType{.name = "Id"}}));

  CHECK_FALSE(symbols.Register(prism::DeclaredType{.name = "InvalidId"}));
  CHECK_FALSE(symbols.Register(prism::DeclaredType{.name = "u32"}));
  CHECK(symbols.FindType("Id") != nullptr);
  CHECK(symbols.FindConstant("Id") == nullptr);
  CHECK(symbols.FindConstant("InvalidId") != nullptr);
  CHECK(symbols.FindType("InvalidId") == nullptr);
  CHECK(symbols.Find("Missing") == nullptr);
}

TEST_CASE("Prism validates external constant defaults", "[prism][compiler]") {
  const auto valid{prism::Compile(
      "extern type Id; extern const Id Invalid; "
      "struct Data { property Id id = Invalid; }")};
  REQUIRE(valid.Succeeded());

  CHECK(
      std::holds_alternative<prism::DeclaredConstant>(
          valid.model.structures[0].properties[0].default_value));

  CHECK_FALSE(
      prism::Compile(
          "extern type Id; extern const Id Invalid; "
          "struct Data { property u64 id = Invalid; }")
          .Succeeded());
  CHECK_FALSE(
      prism::Compile(
          "extern const u32 Value; struct Data { property Value id; }")
          .Succeeded());
}

TEST_CASE("Prism validates typed native constructors", "[prism][compiler]") {
  const auto valid{prism::Compile(
      "extern type Mat { constructor(f32); } "
      "struct Data { property Mat local = Mat(1.0); }")};

  REQUIRE(valid.Succeeded());

  const auto& value{std::get<prism::ConstructorDefault>(
      valid.model.structures[0].properties[0].default_value)};

  REQUIRE(value.arguments.size() == 1);
  CHECK(std::get<float>(value.arguments[0]) == 1.0f);

  CHECK_FALSE(
      prism::Compile(
          "extern type Mat { constructor(f32); } "
          "struct Data { property Mat local = Mat(true); }")
          .Succeeded());

  CHECK_FALSE(
      prism::Compile(
          "extern type Mat { constructor(f32); constructor(f64); } "
          "struct Data { property Mat local = Mat(1.0); }")
          .Succeeded());

  CHECK_FALSE(
      prism::Compile("extern type Mat { constructor(f32); constructor(f32); }")
          .Succeeded());
}

TEST_CASE("Prism declares native generic types", "[prism][compiler]") {
  const auto result{prism::Compile(
      "namespace game; extern type Array<T>; extern type Map<K, V>;")};
  REQUIRE(result.Succeeded());
  REQUIRE(result.model.external_types.size() == 2);

  const auto& array{result.model.external_types[0]};
  REQUIRE(array.type_parameters.size() == 1);
  CHECK(array.type_parameters[0].name == "T");

  const auto& map{result.model.external_types[1]};
  REQUIRE(map.type_parameters.size() == 2);
  CHECK(map.type_parameters[0].name == "K");
  CHECK(map.type_parameters[1].name == "V");

  for (const auto* source :
       {"extern type Array<>;", "extern type Array<T,>;",
        "extern type Map<T, T>;", "extern type Array<u32>;",
        "extern type Array<T>; struct Foo { property Array values; }",
        "extern type Array<T>; extern const Array Empty;",
        "extern type Array<T> { constructor(u32); }"}) {
    CAPTURE(source);
    CHECK_FALSE(prism::Compile(source).Succeeded());
  }
}

TEST_CASE("Prism resolves nested generic property types", "[prism][compiler]") {
  const auto result{prism::Compile(
      "extern type Array<T>; extern type Map<K, V>; "
      "struct Data { property Map<u32, Array<Position>> values; } "
      "struct Position { property f32 x; }")};
  REQUIRE(result.Succeeded());
  REQUIRE(result.model.structures.size() == 2);
  CHECK(result.model.structures[0].name == "Position");

  const auto& map{result.model.structures[1].properties[0].type};
  CHECK(std::get<prism::DeclaredType>(map.definition).name == "Map");
  REQUIRE(map.arguments.size() == 2);
  CHECK(
      std::get<prism::PrimitiveType>(map.arguments[0].definition) ==
      prism::PrimitiveType::kU32);

  const auto& array{map.arguments[1]};
  CHECK(std::get<prism::DeclaredType>(array.definition).name == "Array");
  REQUIRE(array.arguments.size() == 1);
  CHECK(
      std::get<prism::DeclaredType>(array.arguments[0].definition).name ==
      "Position");
}

TEST_CASE(
    "Prism resolves constraints independently on generic arguments",
    "[prism][compiler][validation]") {
  const auto result{prism::Compile(R"(
    @sized extern type List<T>;
    @sized extern type Text;
    @components(f32, x, y) extern type Pair;
    extern type Map<K, V>;
    extern type Fixed<T, u8 N>;
    struct Settings {
      property Map<
        @nonempty @max_length_bytes(32) Text,
        @max_length(4) List<@finite @positive @message("Use positive values.") Pair>
      > entries;
      property Fixed<@range(0, 100) u8, 3> chances;
      property List<Pair> plain;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures.at(0).properties};
  const auto& map{fields.at(0).type};
  REQUIRE(map.HasConstrainedArguments());
  const auto& key{
      std::get<prism::LengthConstraints>(map.arguments.at(0).constraints)};
  CHECK(key.nonempty);
  CHECK(key.max_length_bytes == 32);

  const auto& list{map.arguments.at(1)};
  CHECK(std::get<prism::LengthConstraints>(list.constraints).max_length == 4);
  const auto& pair{std::get<prism::NumericConstraints<float>>(
      list.arguments.at(0).constraints)};
  CHECK(pair.finite);
  CHECK(pair.exclusive_min);
  CHECK(pair.minimum == 0.0f);
  CHECK(pair.minimum_message.text == "Use positive values.");

  const auto& fixed{fields.at(1).type};
  const auto& range{std::get<prism::NumericConstraints<std::uint64_t>>(
      fixed.arguments.at(0).constraints)};
  CHECK(range.maximum == 100);
  REQUIRE(fixed.arguments.at(1).value.has_value());
  CHECK(std::get<std::uint64_t>(*fixed.arguments.at(1).value) == 3);
  CHECK_FALSE(fields.at(2).type.HasConstrainedArguments());
}

TEST_CASE(
    "Nested constraints use the declared argument type and source span",
    "[prism][compiler][validation]") {
  for (const auto* argument : {
           "@max(256) u8",
           "@finite u16",
           "@nonempty f32",
           "@min(1) Text",
           "@negative u8",
           "@max(1) @max(2) u8",
           "@min(4) @max(2) u8",
           "@max_length(0) @nonempty Text",
           "@unknown u8",
       }) {
    CAPTURE(argument);
    const auto source{prism::Concatenate(
        "@sized extern type Text; extern type List<T>; "
        "struct S { property List<List<",
        argument, ">> values; }")};
    const auto result{prism::Compile(source)};
    REQUIRE_FALSE(result.Succeeded());
    REQUIRE_FALSE(result.diagnostics.empty());
    const auto& span{result.diagnostics.front().span};
    CHECK(source.at(span.start.offset) == '@');
    CHECK(span.length > 1);
  }
}

TEST_CASE("Prism rejects invalid generic property types", "[prism][compiler]") {
  for (const auto* source :
       {"extern type Array<T>; struct X { property Array value; }",
        "extern type Array<T>; struct X { property Array<u32, f32> value; }",
        "extern type Array<T>; struct X { property Array<Missing> value; }",
        "extern type Array<T>; struct X { property Array<Array> value; }",
        "struct X { property u32<f32> value; }",
        "struct Y {} struct X { property Y<u32> value; }",
        "extern type Array<T>; struct X { property Array<X> value; }",
        "extern type Array<T>; struct X { property Array<u32> value = 1; }"}) {
    CAPTURE(source);
    const auto result{prism::Compile(source)};
    CHECK_FALSE(result.Succeeded());
    CHECK_FALSE(result.diagnostics.empty());
  }
}

TEST_CASE("Prism resolves integer generic arguments", "[prism][compiler]") {
  const auto result{prism::Compile(
      "extern type Fixed<T, u8 N>; extern type Signed<s8 N>; "
      "struct X { property Fixed<Fixed<u32, 0>, 255> values; "
      "property Signed<-128> negative; }")};
  REQUIRE(result.Succeeded());

  const auto& fixed{result.model.structures[0].properties[0].type};
  REQUIRE(fixed.arguments[1].value.has_value());
  CHECK(std::get<std::uint64_t>(*fixed.arguments[1].value) == 255);

  const auto& negative{result.model.structures[0].properties[1].type};
  REQUIRE(negative.arguments[0].value.has_value());
  CHECK(std::get<std::int64_t>(*negative.arguments[0].value) == -128);

  for (const auto* source :
       {"extern type Fixed<T, u8 N>; struct X { property Fixed<u32, 256> x; }",
        "extern type Fixed<T, u8 N>; struct X { property Fixed<u32, -1> x; }",
        "extern type Fixed<T, u8 N>; struct X { property Fixed<u32, 1.5> x; }",
        "extern type Fixed<T, u8 N>; struct X { property Fixed<u32, u32> x; }",
        "extern type Fixed<T, u8 N>; struct X { property Fixed<1, 2> x; }",
        "extern type Fixed<T, f32 N>;", "extern type Fixed<T, u8 T>;",
        "extern type Fixed<s8 N>; struct X { property Fixed<-129> x; }"}) {
    CAPTURE(source);
    CHECK_FALSE(prism::Compile(source).Succeeded());
  }
}

TEST_CASE(
    "Prism preserves typed inclusive property constraints",
    "[prism][validation]") {
  const auto result{prism::Compile(R"(
    struct Settings {
      @finite @range(-180.0, 180) property f32 angle = -180;
      @max(18446744073709551615) property u64 count;
      @min(-9223372036854775808) @max(0) property s64 delta = 0;
      @min(0.125) property f64 speed = 0.125;
      property bool enabled;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures.at(0).properties};
  REQUIRE(fields.size() == 5);

  using namespace prism;
  const auto& angle{
      std::get<NumericConstraints<float>>(fields[0].type.constraints)};
  CHECK(angle.finite);
  CHECK(angle.minimum == -180.0f);
  CHECK(angle.maximum == 180.0f);

  const auto& count{
      std::get<NumericConstraints<std::uint64_t>>(fields[1].type.constraints)};
  CHECK(count.maximum == std::numeric_limits<std::uint64_t>::max());
  CHECK_FALSE(count.minimum.has_value());

  const auto& delta{
      std::get<NumericConstraints<std::int64_t>>(fields[2].type.constraints)};
  CHECK(delta.minimum == std::numeric_limits<std::int64_t>::min());
  CHECK(delta.maximum == 0);

  CHECK(
      std::get<NumericConstraints<double>>(fields[3].type.constraints)
          .minimum == 0.125);
  CHECK(std::holds_alternative<std::monostate>(fields[4].type.constraints));
}

TEST_CASE(
    "Prism resolves half_pi at the bound's floating-point precision",
    "[prism][validation]") {
  const auto result{prism::Compile(
      "struct Angles { @exclusive_max(half_pi) property f32 cone;"
      " @min(half_pi) property f64 angle = 2; }")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures.at(0).properties};
  CHECK(
      std::get<prism::NumericConstraints<float>>(fields[0].type.constraints)
          .maximum == std::numbers::pi_v<float> / 2);
  CHECK(
      std::get<prism::NumericConstraints<double>>(fields[1].type.constraints)
          .minimum == std::numbers::pi / 2);
}

TEST_CASE(
    "Named bounds apply to scalar ranges and vector components",
    "[prism][validation]") {
  const auto result{prism::Compile(R"(
    @components(f32, x, y) extern type Pair;
    struct Angles {
      @range(pi, two_pi) property f64 rotation = 4;
      @exclusive_min(pi) @max(two_pi) property Pair limits;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures.at(0).properties};
  const auto& rotation{std::get<prism::NumericConstraints<double>>(
      fields.at(0).type.constraints)};
  CHECK(rotation.minimum == std::numbers::pi);
  CHECK(rotation.maximum == 2 * std::numbers::pi);

  const auto& limits{std::get<prism::NumericConstraints<float>>(
      fields.at(1).type.constraints)};
  CHECK(limits.minimum == std::numbers::pi_v<float>);
  CHECK(limits.exclusive_min);
  CHECK(limits.maximum == 2 * std::numbers::pi_v<float>);
}

TEST_CASE(
    "Bound names preserve native constant lookup in defaults",
    "[prism][validation]") {
  const auto result{prism::Compile(
      "extern const f32 pi; struct S { @max(pi) property f32 x = pi; }")};
  REQUIRE(result.Succeeded());

  const auto& field{result.model.structures.at(0).properties.at(0)};
  CHECK(std::get<prism::DeclaredConstant>(field.default_value).name == "pi");
  CHECK(
      std::get<prism::NumericConstraints<float>>(field.type.constraints)
          .maximum == std::numbers::pi_v<float>);
}

TEST_CASE(
    "Length constraints follow imported sized declarations",
    "[prism][validation]") {
  const auto native{
      prism::Compile("namespace game; @sized extern type Inventory<T>;")};
  REQUIRE(native.Succeeded());
  const auto result{prism::Compile(
      "import game.Inventory; struct Player {"
      "@nonempty @max_length(8) @max_length_bytes(u16_max) "
      "property Inventory<@positive u32> items; }",
      [&](const auto&, prism::Symbol& symbol) {
        symbol = native.model.external_types.at(0);
        return true;
      })};
  REQUIRE(result.Succeeded());

  const auto& field{result.model.structures.at(0).properties.at(0)};
  const auto& length{
      std::get<prism::LengthConstraints>(field.type.constraints)};
  CHECK(length.nonempty);
  CHECK(length.max_length == 8);
  CHECK(length.max_length_bytes == 65535);
  const auto& item{field.type.arguments.at(0)};
  CHECK(
      std::get<prism::NumericConstraints<std::uint64_t>>(item.constraints)
          .exclusive_min);
}

TEST_CASE(
    "Prism resolves typed equality and excluded values",
    "[prism][validation]") {
  const auto result{prism::Compile(R"(
    struct Settings {
      @equal(s64_min) property s64 id = s64_min;
      @zero property f32 offset = -0.0;
      @nonzero @not_equal(0xff) property u8 slot = 1;
      @range(1, 1.0000001192092896) @not_equal(1)
      property f32 point = 1.0000001192092896;
      @not_equal(u64_max) @min(18446744073709551614)
      property u64 index = 18446744073709551614;
    }
  )")};
  REQUIRE(result.Succeeded());

  using namespace prism;
  const auto& fields{result.model.structures.at(0).properties};
  CHECK(
      std::get<NumericConstraints<std::int64_t>>(fields[0].type.constraints)
          .equal == std::numeric_limits<std::int64_t>::min());
  CHECK(
      std::get<NumericConstraints<float>>(fields[1].type.constraints).equal ==
      0.0f);

  const auto& slot{
      std::get<NumericConstraints<std::uint64_t>>(fields[2].type.constraints)};
  CHECK_FALSE(slot.Accepts(0));
  CHECK(slot.Accepts(1));
  CHECK_FALSE(slot.Accepts(255));
}

TEST_CASE(
    "Prism rejects impossible or malformed literal comparisons",
    "[prism][validation]") {
  for (const auto* field :
       {"@equal property u8 n;",
        "@not_equal(1, 2) property u8 n;",
        "@nonzero(1) property f32 n;",
        "@zero(0) property u8 n;",
        "@equal(256) property u8 n;",
        "@not_equal(-1) property u8 n;",
        "@equal(true) property bool n;",
        "@equal(1) @zero property s32 n;",
        "@nonzero @not_equal(-0.0) property f32 n;",
        "@zero @nonzero property u8 n;",
        "@equal(1) @exclusive_min(1) property u16 n;",
        "@equal(3) property u32 n = 4;",
        "@nonzero property f64 n = -0.0;",
        "@not_equal(u64_max) property u64 n = u64_max;",
        "@range(1, 2) @not_equal(2) @not_equal(1) property u8 n;",
        "@min(u64_max) @not_equal(u64_max) property u64 n;",
        "@max(s64_min) @not_equal(s64_min) property s64 n;",
        "@range(1, 1.0000001192092896) @not_equal(1) "
        "@not_equal(1.0000001192092896) property f32 n;",
        "@zero @when(mode == 1) @positive property f32 n;",
        "@nonzero @when(mode == 1) @zero property f32 n;",
        "@not_equal(2) @when(mode == 1) @equal(2) property u8 n;",
        "@range(1, 2) @not_equal(1) @when(mode == 1) @not_equal(2) property u8 "
        "n;",
        "property List<@zero @nonzero f32> items;"}) {
    CAPTURE(field);
    const auto result{prism::Compile(
        prism::Concatenate(
            "extern type List<T>; struct S { property u8 mode; ", field,
            " }"))};
    CHECK_FALSE(result.Succeeded());
    CHECK_FALSE(result.diagnostics.empty());
  }
}

TEST_CASE(
    "Prism rejects malformed and incompatible constraints",
    "[prism][validation]") {
  for (const auto* field :
       {"@negative property u8 id;",
        "@positive @min(0) property s8 id;",
        "@negative property f32 id = -0.0;",
        "@positive(1) property f32 id;",
        "@exclusive_min(255) property u8 id;",
        "@exclusive_max(-128) property s8 id;",
        "@min(1) @exclusive_min(2) property f32 id;",
        "@exclusive_min(1) @exclusive_max(2) property u32 id;",
        "@exclusive_min(1) @exclusive_max(1.0000001192092896) property f32 id;",
        "@exclusive_max(1) property f32 id = 1;",
        "@exclusive_max(half_pi) property f32 id = 1.5707963267948966;",
        "@max(half_pi) property u32 id;",
        "@min(pi) property s32 id;",
        "@max_length(two_pi) property Text id;",
        "@range(two_pi, pi) property f64 id;",
        "@max(pi) property f32 id = 4;",
        "@max(unknown_bound) property f64 id;",
        "@unknown property u32 id;",
        "@finite property u8 id;",
        "@finite(1) property f32 id;",
        "@finite @finite property f64 id;",
        "@max(2) property bool id;",
        "@range(1) property s32 id;",
        "@min() property u8 id;",
        "@min(-1) property u8 id;",
        "@max(256) property u8 id;",
        "@min(1.5) property s32 id;",
        "@range(5, 1) property f32 id;",
        "@max(1) @min(2) property s8 id;",
        "@range(1,2) @min(1) property u32 id;",
        "@range(1,2) property u32 id = 3;",
        "@nonempty property Handle id;",
        "@min(1) property Text id;",
        "@nonempty @max_length(0) property Text id;",
        "@max_length(-1) property Text id;",
        "@max_length_bytes(-1) property Text id;",
        "@max_length_bytes(1.5) property Text id;",
        "@max_length_bytes(1,2) property Text id;",
        "@max_length_bytes(1) @max_length_bytes(2) property Text id;",
        "@max_length_bytes(4) property u32 id;",
        "@max_length(2,3) property Text id;",
        "@max_length(1) @max_length(2) property Text id;",
        "@nonempty @nonempty property Text id;",
        "@finite"}) {
    CAPTURE(field);
    const auto result{prism::Compile(
        prism::Concatenate(
            "extern type Handle; @sized extern type Text; struct S {\n", field,
            "\n}"))};
    REQUIRE_FALSE(result.Succeeded());
    REQUIRE_FALSE(result.diagnostics.empty());
    CHECK(result.model.structures.empty());
  }

  const auto invalid{
      prism::Compile("struct S {\n @max(300) property u8 id; }")};
  REQUIRE_FALSE(invalid.diagnostics.empty());
  CHECK(invalid.diagnostics[0].span.start.line == 2);
  CHECK(invalid.diagnostics[0].span.start.column == 2);
  CHECK(invalid.diagnostics[0].span.length == 9);
}

TEST_CASE(
    "Component constraints require an explicit numeric layout", "[prism]") {
  for (const auto* source :
       {"@components(f32) extern type Pair;",
        "@components(bool, x, y) extern type Pair;",
        "@components(f32, x, x) extern type Pair;",
        "@components(f32, x, y) extern type Pair<T>;",
        "@components(s32, x, y) extern type Pair; struct S { @finite property "
        "Pair point; }",
        "extern type Pair; struct S { @min(0) property Pair point; }"}) {
    CAPTURE(source);
    CHECK_FALSE(prism::Compile(source).Succeeded());
  }
}

TEST_CASE("Named masks may combine independently declared bits", "[prism]") {
  const auto result{prism::Compile(R"(
    @flags enum ModeFlags : u8 {
      Both = 0x3;
      First = 0x1;
      Second = 0x2;
      Third = 0x8;
      All = Both | Third;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& flags{*result.model.enums.front().enumeration};
  CHECK(flags.AllowedBits() == 0xb);
  CHECK(std::get<std::uint64_t>(flags.members.back().value) == 0xb);
  CHECK_FALSE(flags.AcceptsValue(std::uint64_t{0x4}));
}

TEST_CASE("Prism primitive limits follow numeric_limits", "[prism]") {
  for (const auto& entry : prism::kPrimitiveTypes) {
    const std::string_view type{entry.spelling};
    CAPTURE(type);

    const auto source{prism::Concatenate(
        "struct S { property ", type, " lo = ", type, "_min; property ", type,
        " hi = ", type, "_max; }")};

    const auto result{prism::Compile(source)};
    REQUIRE(result.Succeeded());

    const auto& fields{result.model.structures[0].properties};
    CHECK(fields[0].default_value.index() == fields[1].default_value.index());
  }

  const auto result{prism::Compile(R"(
    struct S {
      @range(s64_min, s64_max) property s64 low = s64_min;
      @range(f32_lowest, f32_max) property f32 small = f32_min;
      property f64 negative = f64_lowest;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures[0].properties};
  CHECK(
      std::get<std::int64_t>(fields[0].default_value) ==
      std::numeric_limits<std::int64_t>::min());
  CHECK(
      std::get<float>(fields[1].default_value) ==
      std::numeric_limits<float>::min());
  CHECK(
      std::get<double>(fields[2].default_value) ==
      std::numeric_limits<double>::lowest());
  CHECK_FALSE(
      prism::Compile("struct S { property s8 x = s16_min; }").Succeeded());
}

TEST_CASE("Unsigned limits work as bounds and defaults", "[prism]") {
  const auto result{prism::Compile(R"(
    @sized extern type List<T>;
    struct S {
      @max_length(u16_max) property List<u8> small;
      @max_length(u32_max) property List<u8> large;
      property u64 index = u64_max;
    }
  )")};
  REQUIRE(result.Succeeded());

  const auto& fields{result.model.structures[0].properties};
  CHECK(
      std::get<prism::LengthConstraints>(fields[0].type.constraints)
          .max_length == 65535);
  CHECK(
      std::get<prism::LengthConstraints>(fields[1].type.constraints)
          .max_length == 4294967295ULL);

  CHECK_FALSE(
      prism::Compile("struct S { @max(u16_max) property u8 x; }").Succeeded());
  CHECK_FALSE(
      prism::Compile("struct S { property u8 x = u32_max; }").Succeeded());
}

TEST_CASE(
    "Prism directs removed conditional annotations to @when",
    "[prism][compiler]") {
  for (const auto* rule :
       {"@required_if(mode, 1)", "@nonempty_if(mode, 1)",
        "@positive_if(mode, 1)", "@negative_if(mode, 1)", "@zero_if(mode, 1)",
        "@nonzero_if(mode, 1)", "@equal_if(mode, 1, 3)",
        "@not_equal_if(mode, 1, 3)"}) {
    CAPTURE(rule);
    const auto result{prism::Compile(
        prism::Concatenate(
            "struct S { property u8 mode; ", rule, " property s32 value; }"))};
    REQUIRE_FALSE(result.Succeeded());
    CHECK(
        std::string_view{result.diagnostics.at(0).message}.find("@when") !=
        std::string_view::npos);
  }
}

TEST_CASE(
    "Prism resolves typed sibling relationships and literal defaults",
    "[prism]") {
  for (const auto* field :
       {"@less_than(missing) property u8 x;",
        "@greater_than(x) property u8 x;",
        "@less_equal(limit) property s8 x;",
        "@greater_equal(limit) property f32 x;",
        "@less_than(limit) property u8 x = 1;",
        "@when(limit == 1) @negative property u8 x;",
        "@when(limit == 1) @negative property s32 x = 0;",
        "@when(limit == 1) @nonzero property f32 x = -0.0;",
        "@when(limit == 1) @zero property s32 x = -1;",
        "@when(limit == 1) @zero @when(limit == 1) @nonzero property s32 x;",
        "@when(limit == 1) @nonempty property u8 x;",
        "@required @when(limit == 1) @required property bool x;",
        "@when(unknown == 1) @required property bool x;",
        "@when(limit == 1) @not_equal property u8 x;",
        "@when(limit == 1) @not_equal(256) property u8 x;",
        "@when(limit == 1) @not_equal(u8_max) property u8 x = 255;",
        "@when(limit == 1) @equal(4) @when(limit == 1) @not_equal(4) property "
        "u8 x;",
        "@when(limit == 1) @equal property u8 x;",
        "@when(limit == 1) @equal(256) property u8 x;",
        "@when(limit == 1) @equal(4) property u8 x = 3;",
        "@max(3) @when(limit == 1) @equal(4) property u8 x;",
        "@when(limit == 1) @equal(4) @when(limit == 1) @equal(5) property u8 "
        "x;",
        "@when(limit == 1) @positive property f32 x = -1;",
        "@when(limit == 1) @positive property f32 x = 0;",
        "@when(limit == 256) @positive property f32 x;",
        "@less_than(limit) @less_than(limit) property u8 x;",
        "@greater_than(limit, 2) property u8 x;"}) {
    CAPTURE(field);
    const auto result{prism::Compile(
        prism::Concatenate("struct S { ", field, " property u8 limit = 1; }"))};
    CHECK_FALSE(result.Succeeded());
  }
}

TEST_CASE(
    "Prism requires a single well-formed message after its constraint",
    "[prism]") {
  for (const auto* annotations :
       {R"(@message("orphan") @min(0))",
        R"(@positive @message("a") @message("b"))", R"(@positive @message())",
        R"(@positive @message(2))", R"(@positive @message(" "))",
        R"(@positive @message("embedded\u0000null"))",
        R"(@positive @message("delete\u007f"))",
        R"(@positive @message("line\nbreak"))",
        R"(@positive @message("bad\q"))", R"(@positive @message("unfinished))",
        R"(@positive @message("text", ""))",
        R"(@positive @message("text", "invalid key"))",
        R"(@positive @message("text", "key", "extra"))", R"(@min("2"))"}) {
    CAPTURE(annotations);
    const auto result{prism::Compile(
        prism::Concatenate(
            "struct A { ", annotations, " property s32 value; }"))};
    CHECK_FALSE(result.Succeeded());
  }

  std::string source{"struct A { @positive @message(\""};
  source.append(prism::kMaxMessageBytes, 'a');
  const std::string end{"\") property f32 x; }"};
  CHECK(prism::Compile(prism::Concatenate(source, end)).Succeeded());
  CHECK_FALSE(prism::Compile(prism::Concatenate(source, "a", end)).Succeeded());
}

TEST_CASE(
    "Prism distinguishes duplicate rules from empty intersections",
    "[prism][compiler]") {
  const auto check{[](std::string_view rules, std::string_view reason) {
    CAPTURE(rules);
    const auto source{prism::Concatenate(
        "@sized extern type Text; struct S { property bool active; ",
        "property u8 limit; ", rules, " }")};
    const auto result{prism::Compile(source)};
    REQUIRE_FALSE(result.Succeeded());
    REQUIRE(result.diagnostics.size() == 1);
    const auto& diagnostic{result.diagnostics.front()};
    CHECK(std::string_view{diagnostic.message}.starts_with(reason));
    CHECK(diagnostic.span.start.offset >= source.rfind('@'));
  }};

  for (const auto* field :
       {"@finite @when(active) @finite property f32 x;",
        "@positive @when(active) @exclusive_min(0) property s32 x;",
        "@zero @when(active) @equal(0) property u8 x;",
        "@nonzero @when(active) @not_equal(0) property f32 x;",
        "@max(255) @when(active) @max(u8_max) property u8 x;",
        "@nonempty @when(active) @nonempty property Text x;",
        "@max_length(5) @when(active) @max_length(5) property Text x;",
        "@max_length_bytes(5) @when(active) @max_length_bytes(5) property Text "
        "x;",
        "@when(!active) @required @when(active == false) @required property u8 "
        "x;",
        "@less_than(limit) @when(active) @less_than(limit) property u8 x;"}) {
    check(field, "duplicate");
  }

  check(
      "@when(active) @zero @when(active) @equal(1) property u8 x;",
      "contradictory equality constraints");
  check(
      "@when(active) @zero @when(active) @equal(0) property u8 x;",
      "duplicate equality constraint");
  check(
      "@less_than(limit) @greater_equal(limit) property u8 x;",
      "contradictory property comparisons");
  check(
      "@less_equal(limit) @when(active) @greater_than(limit) property u8 x;",
      "contradictory property comparisons");
  check(
      "@when(active) @less_than(limit) "
      "@when(active != false) @greater_than(limit) property u8 x;",
      "contradictory property comparisons");
  check(
      "@range(1, 2) @not_equal(1) @when(active) @not_equal(2) property u8 x;",
      "no representable value");
}

TEST_CASE("Prism checks every rule in a @when block", "[prism][compiler]") {
  for (const auto* rules :
       {"@when(active) { @min(1) @max(0) }",
        "@when(active) { @max(1) @nonempty }",
        "@when(active) { @positive @required } @when(active) @required",
        "@when(active) @zero @when(active) { @required @positive }",
        "@when(active) { @positive @max(5) } @max(5)",
        "@when(!active) { @max(5) @positive }"}) {
    CAPTURE(rules);
    const auto result{prism::Compile(
        prism::Concatenate(
            "struct S { property bool active = false; ", rules,
            " property u8 count = 0; }"))};
    CHECK_FALSE(result.Succeeded());
  }
}

TEST_CASE(
    "Prism keeps independent guards and nonempty intersections",
    "[prism][compiler]") {
  const auto result{prism::Compile(R"(
    struct S {
      property bool active;
      property u8 limit;
      @min(0) @when(active) @positive @when(!active) @zero property f32 x;
      @less_equal(limit) @when(active) @greater_equal(limit) property u8 y;
      @when(active) @less_than(limit)
      @when(!active) @greater_equal(limit) property u8 z;
    }
  )")};
  REQUIRE(result.Succeeded());
}

TEST_CASE(
    "Prism groups repeated conditions after growing the lookup",
    "[prism][compiler]") {
  std::string source{"struct S { property u32 slot; property bool enabled; "};
  constexpr std::size_t kCount{64};
  for (std::size_t i{0}; i < kCount; ++i) {
    source += prism::Concatenate(
        "@when(enabled && slot == ", std::to_string(i), ") @min(1) ");
  }
  source += "@when(enabled != false && slot == 0x0) @max(7) property u8 x; }";
  const auto result{prism::Compile(source)};
  REQUIRE(result.Succeeded());
  const auto& groups{
      result.model.structures.at(0).properties.at(2).conditional};
  REQUIRE(groups.size() == kCount);
  const auto& first{std::get<prism::NumericConstraints<std::uint64_t>>(
      groups.front().constraints)};
  CHECK(first.minimum == 1);
  CHECK(first.maximum == 7);
}

TEST_CASE(
    "Prism resolves typed @when guards after all fields", "[prism][compiler]") {
  const auto result{prism::Compile(R"(
    enum Mode : u8 { Fixed = 1; Tracking = 2; }
    @sized extern type Text;
    @components(f32, x, y) extern type Pair;
    struct Turret {
      @when(mode == Mode.Tracking) @positive @message("Choose a range.", "range")
      @when(mode == Mode.Tracking) @required
      @when(mode == Mode.Fixed) @zero
      @finite @min(0)
      property f32 range = 0;

      @when(enabled != false) @nonempty
      @when(enabled != false) @max_length(12)
      property Text name;

      @when(slot == u8_max) @less_than(range)
      property f32 offset = 1;

      @when(weight == 0.5) @nonzero property Pair direction;

      @alias("targeting") property Mode mode = Mode.Fixed;
      property bool enabled = false;
      property u8 slot = 1;
      property f32 weight = 1;
    }
  )")};
  REQUIRE(result.Succeeded());
  const auto& fields{result.model.structures.at(0).properties};
  const auto& range{fields.at(0)};
  const auto& ordinary{
      std::get<prism::NumericConstraints<float>>(range.type.constraints)};
  CHECK(ordinary.finite);
  CHECK_FALSE(ordinary.exclusive_min);
  CHECK_FALSE(range.authoring.is_required);

  REQUIRE(range.conditional.size() == 2);
  const auto& tracking{range.conditional.front()};
  CHECK(tracking.condition.property == "mode");
  CHECK(tracking.condition.enum_member == "Tracking");
  const auto matches{[](const prism::PropertyCondition& condition,
                        prism::PrimitiveValue value) {
    return condition
        .Evaluate([&](std::string_view) { return std::optional{value}; })
        .value();
  }};
  CHECK(matches(tracking.condition, std::uint64_t{2}));
  CHECK(tracking.required.has_value());
  const auto& bounds{
      std::get<prism::NumericConstraints<float>>(tracking.constraints)};
  CHECK(bounds.exclusive_min);
  CHECK(bounds.minimum_message.key == "range");
  CHECK(
      std::get<prism::NumericConstraints<float>>(
          range.conditional.back().constraints)
          .equal == 0);

  const auto& name{fields.at(1).conditional.at(0)};
  CHECK(matches(name.condition, true));
  CHECK_FALSE(matches(name.condition, false));
  const auto& length{std::get<prism::LengthConstraints>(name.constraints)};
  CHECK(length.nonempty);
  CHECK(length.max_length == 12);

  const auto& offset{fields.at(2)};
  CHECK(offset.relations.empty());
  CHECK(matches(offset.conditional.at(0).condition, std::uint64_t{255}));
  CHECK(offset.conditional.at(0).relations.at(0).other == "range");
  CHECK(matches(fields.at(3).conditional.at(0).condition, 0.5f));
}

TEST_CASE(
    "Prism checks guarded rules even with inactive defaults",
    "[prism][compiler]") {
  for (const auto* field :
       {"@when(missing == 0) @positive property u8 n;",
        "@when(n == 0) @positive property u8 n;",
        "@when(alias == 1) @positive property u8 n;",
        "@when(x == 256) @positive property u8 n;",
        "@when(x == true) @positive property u8 n;",
        "@when(x == Mode.On) @positive property u8 n;",
        "@when(mode == Other.On) @positive property u8 n;",
        "@when(mode == Mode.Unknown) @positive property u8 n;",
        "@when(mode == 1) @positive property u8 n;",
        "@when(text == 1) @positive property u8 n;",
        "@when(x == 2) @finite property u8 n;",
        "@when(x == 2) @max_length(1) property f32 n;",
        "@when(x == 2) @less_than(x) property f32 n;",
        "@when(x == 2) @required(1) property u8 n;",
        "@required @when(x == 2) @required property u8 n;",
        "@when(x == 1) @positive property u8 n = 0;",
        "@when(x != 2) @less_than(x) property u8 n = 2;",
        "@when(x == 2) @min(4) @when(x == 0x2) @max(3) property u8 n;",
        "@when(x == 2) @positive @max(0) property f32 n;",
        "@nonempty @when(x == 2) @max_length(0) property Text n;",
        "@range(1, 3) @not_equal(2) @when(x == 2) @equal(2) property u8 n;"}) {
    CAPTURE(field);
    const auto result{prism::Compile(
        prism::Concatenate(
            "enum Mode : u8 { @reserved Unknown = 0; On = 1; } "
            "@sized extern type Text; struct S { @alias(\"alias\") property u8 "
            "x = 1; "
            "property Mode mode; property Text text; ",
            field, " }"))};
    CHECK_FALSE(result.Succeeded());
    CHECK_FALSE(result.diagnostics.empty());
    CHECK(result.model.structures.empty());
  }
}

TEST_CASE(
    "Prism evaluates grouped guards in precedence order", "[prism][compiler]") {
  const auto result{prism::Compile(R"(
    struct S {
      property bool a;
      property bool b;
      property bool c;
      @when(a || b && !c) @positive
      @when((a || b) && !c) @max(12)
      @when(!(a || b) && !!c) @zero
      property s32 n;
    }
  )")};
  REQUIRE(result.Succeeded());
  const auto& groups{
      result.model.structures.at(0).properties.at(3).conditional};
  REQUIRE(groups.size() == 3);

  for (unsigned mask{0}; mask < 8; ++mask) {
    CAPTURE(mask);
    const bool a{(mask & 1) != 0};
    const bool b{(mask & 2) != 0};
    const bool c{(mask & 4) != 0};
    std::string reads{};
    const auto lookup{
        [&](std::string_view name) -> std::optional<prism::PrimitiveValue> {
          reads += name;
          if (name == "a") return a;
          if (name == "b") return b;
          if (name == "c") return c;
          return std::nullopt;
        }};

    CHECK(groups[0].condition.Evaluate(lookup).value() == (a || (b && !c)));
    CHECK(reads == (a ? "a" : b ? "abc" : "ab"));
    CHECK(groups[1].condition.Evaluate(lookup).value() == ((a || b) && !c));
    CHECK(groups[2].condition.Evaluate(lookup).value() == (!(a || b) && c));
  }
}

TEST_CASE(
    "Prism checks guarded defaults only for known true conditions",
    "[prism][compiler]") {
  const auto compile{[](std::string_view guard) {
    return prism::Compile(
        prism::Concatenate(
            "enum Mode : u8 { Fixed = 1; Tracking = 2; } struct S { @when(",
            guard,
            ") @positive property f32 range = 0; "
            "property Mode mode = Mode.Tracking; property bool paused = false; "
            "property bool enabled; }"));
  }};

  CHECK(compile("!enabled").Succeeded());
  CHECK(compile("enabled || paused").Succeeded());
  CHECK(compile("!(enabled && mode == Mode.Tracking)").Succeeded());
  CHECK(compile("!paused && mode != Mode.Tracking").Succeeded());

  for (const auto* guard :
       {"enabled || !paused", "!(enabled && paused)",
        "mode == Mode.Tracking && !paused"}) {
    CAPTURE(guard);
    const auto result{compile(guard)};
    REQUIRE_FALSE(result.Succeeded());
    CHECK(
        std::string_view{result.diagnostics.at(0).message} ==
        "default value violates guarded constraint");
  }
}

TEST_CASE(
    "Prism type-checks short-circuited branches and groups equivalent guards",
    "[prism][compiler]") {
  for (const auto* rule :
       {"@when(active || missing) @positive",
        "@when(!active && n == 1) @positive", "@when(active || slot) @positive",
        "@when(!active && slot == 256) @positive",
        "@when(active || slot == 0) @min(4) "
        "@when(!!active || !(slot != 0)) @max(3)"}) {
    CAPTURE(rule);
    const auto result{prism::Compile(
        prism::Concatenate(
            "struct S { property bool active = true; property u8 slot = 1; ",
            rule, " property u8 n; }"))};
    CHECK_FALSE(result.Succeeded());
    CHECK_FALSE(result.diagnostics.empty());
  }
}
