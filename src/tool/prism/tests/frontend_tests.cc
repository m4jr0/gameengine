// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
#include "prism/semantic/condition.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
#include <vector>

#include "catch2/catch_test_macros.hpp"
////////////////////////////////////////////////////////////////////////////////

TEST_CASE("Prism lexer skips comments", "[prism][lexer]") {
  prism::Lexer lexer{
      "// Foobar.\nstruct Foo { /* Foo.\nBar. */ property u32 id; }"};
  const prism::TokenType types[]{
      prism::TokenType::kStruct,     prism::TokenType::kIdentifier,
      prism::TokenType::kLeftBrace,  prism::TokenType::kProperty,
      prism::TokenType::kIdentifier, prism::TokenType::kIdentifier,
      prism::TokenType::kSemicolon,  prism::TokenType::kRightBrace,
      prism::TokenType::kEndOfFile};

  for (const auto type : types) {
    REQUIRE(lexer.NextToken().type == type);
  }
}

TEST_CASE("Prism parser accepts structures", "[prism][parser]") {
  prism::Lexer parser_lexer{"struct Foo { property u32 bar; }"};
  prism::Parser parser{parser_lexer};
  prism::CompilationUnit unit{};
  std::vector<prism::Diagnostic> diagnostics{};

  REQUIRE(parser.ParseCompilationUnit(unit, diagnostics));
  REQUIRE(unit.structures.size() == 1);
  CHECK(unit.structures[0].name == "Foo");

  REQUIRE(unit.structures[0].properties.size() == 1);
  CHECK(unit.structures[0].properties[0].name == "bar");
}

TEST_CASE("Prism parser rejects unterminated comments", "[prism][parser]") {
  prism::Lexer invalid_lexer{"struct Foo { /* Unterminated"};
  prism::Parser invalid_parser{invalid_lexer};
  prism::CompilationUnit invalid_unit{};
  std::vector<prism::Diagnostic> errors{};

  CHECK_FALSE(invalid_parser.ParseCompilationUnit(invalid_unit, errors));
  CHECK_FALSE(errors.empty());
  CHECK(invalid_unit.structures.empty());
}

TEST_CASE("Prism declaration index retains names only", "[prism][parser]") {
  prism::Lexer lexer{
      "namespace game; struct Foo { property u32 id; } "
      "extern type Id; extern const Id Invalid;"};
  prism::Parser parser{lexer};
  prism::DeclarationIndex index{};
  std::vector<prism::Diagnostic> diagnostics{};

  REQUIRE(parser.ParseDeclarationIndex(index, diagnostics));
  REQUIRE(index.namespace_segments.size() == 1);
  CHECK(index.namespace_segments[0] == "game");

  REQUIRE(index.declarations.size() == 3);
  CHECK(index.declarations[0].name == "Foo");
  CHECK_FALSE(index.declarations[0].is_external);

  CHECK(index.declarations[1].name == "Id");
  CHECK(index.declarations[1].is_external);

  CHECK(index.declarations[2].name == "Invalid");
  CHECK(index.declarations[2].is_external);
}

TEST_CASE("Prism parser accepts nested type expressions", "[prism][parser]") {
  prism::Lexer lexer{
      "struct Foo { property Map<u32, Array<Array<f32>>> values; }"};
  prism::Parser parser{lexer};
  prism::CompilationUnit unit{};
  std::vector<prism::Diagnostic> diagnostics{};

  REQUIRE(parser.ParseCompilationUnit(unit, diagnostics));
  REQUIRE(unit.structures.size() == 1);
  REQUIRE(unit.structures[0].properties.size() == 1);

  const auto& type{unit.structures[0].properties[0].type};
  CHECK(type.name == "Map");
  REQUIRE(type.arguments.size() == 2);
  CHECK(type.arguments[0].name == "u32");

  CHECK(type.arguments[1].name == "Array");
  REQUIRE(type.arguments[1].arguments.size() == 1);

  const auto& nested{type.arguments[1].arguments[0]};
  CHECK(nested.name == "Array");
  REQUIRE(nested.arguments.size() == 1);
  CHECK(nested.arguments[0].name == "f32");
}

TEST_CASE(
    "Type arguments keep their own constraints and messages",
    "[prism][parser]") {
  constexpr std::string_view kSource{R"(
    struct Scores {
      @max_length(5) property Array<
        @nonempty Array<@range(0, 100) @message("Invalid score.", "score") u8>
      > values;
    }
  )"};
  std::vector<prism::Diagnostic> diagnostics{};
  prism::Lexer lexer{kSource};
  prism::Parser parser{lexer};
  prism::CompilationUnit unit{};
  REQUIRE(parser.ParseCompilationUnit(unit, diagnostics));

  const auto& outer{unit.structures.at(0).properties.at(0).type};
  const auto& inner{outer.arguments.at(0)};
  const auto& item{inner.arguments.at(0)};
  CHECK(outer.constraints.at(0).name == "max_length");
  CHECK(inner.constraints.at(0).name == "nonempty");
  CHECK(inner.constraints.at(0).message.text.empty());

  const auto& range{item.constraints.at(0)};
  CHECK(
      kSource.substr(range.span.start.offset, range.span.length) ==
      "@range(0, 100)");
  CHECK(range.message.text == "Invalid score.");
  CHECK(range.message.key == "score");

  prism::Lexer index_lexer{kSource};
  prism::Parser index_parser{index_lexer};
  prism::DeclarationIndex index{};
  REQUIRE(index_parser.ParseDeclarationIndex(index, diagnostics));
  REQUIRE(index.declarations.size() == 1);
  CHECK(index.declarations.front().name == "Scores");
}

TEST_CASE("Prism parser rejects malformed type expressions",
          "[prism][parser]") {
  for (
      const auto* source : {
          "struct Foo { property Array<> values; }",
          "struct Foo { property Array<u32,> values; }",
          "struct Foo { property Array<u32 values; }",
          "struct Foo { property Array<@positive> values; }",
          "struct Foo { property Array<@max(1 u8> values; }",
          "struct Foo { property Fixed<u8, @min(1) 4> values; }",
          "struct Foo { property Array<@required u8> values; }",
          R"(struct Foo { property Array<@alias("key") u8> values; })",
          R"(struct Foo { property Array<@meta("key") u8> values; })",
          "struct Foo { property Array<@less_than(other) u8> values; }",
          "struct Foo { property Array<@when(mode == 1) @positive u8> values; "
          "}",
          R"(struct Foo { @nonempty property Array<@message("bad") u8> values; })",
          R"(struct Foo { property Map<@min(1) u8, @message("bad") u8> values; })",
          R"(struct Foo { property Array<@min(1) @message("a") @message("b") u8> values; })",
      }) {
    CAPTURE(source);
    prism::Lexer lexer{source};
    prism::Parser parser{lexer};
    prism::CompilationUnit unit{};
    std::vector<prism::Diagnostic> diagnostics{};
    CHECK_FALSE(parser.ParseCompilationUnit(unit, diagnostics));
    CHECK_FALSE(diagnostics.empty());

    prism::Lexer index_lexer{source};
    prism::Parser index_parser{index_lexer};
    prism::DeclarationIndex index{};
    diagnostics.clear();
    CHECK_FALSE(index_parser.ParseDeclarationIndex(index, diagnostics));
    CHECK_FALSE(diagnostics.empty());
  }
}

TEST_CASE(
    "Prism preserves annotation boundaries in both parser modes",
    "[prism][parser]") {
  constexpr std::string_view kSource{R"prism(
    @sized extern type List<T>;
    @components(f32, x, y) extern type Pair;
    enum Mode : u8 { @reserved Unknown = 0; @alias("a\u0062") Active = 1; }
    @meta("game.type", "A\"B") @meta("game.tag")
    struct Example {
      property Mode mode = Mode.Active;
      @required @max(10) @message("Too large.")
      @when(mode == Mode.Active) @positive @message("Must be \u003e 0", "value.min")
      property f32 value = 2;
    }
  )prism"};

  std::vector<prism::Diagnostic> diagnostics{};
  prism::Lexer lexer{kSource};
  prism::Parser parser{lexer};
  prism::CompilationUnit unit{};
  REQUIRE(parser.ParseCompilationUnit(unit, diagnostics));

  REQUIRE(unit.external_types.size() == 2);
  CHECK(unit.external_types[0].is_sized);
  CHECK(unit.external_types[1].components.size() == 3);

  REQUIRE(unit.enums.size() == 1);
  REQUIRE(unit.enums[0].members.size() == 2);
  CHECK(unit.enums[0].members[0].is_reserved);
  CHECK(unit.enums[0].members[1].alias == "ab");

  REQUIRE(unit.structures.size() == 1);
  const auto& structure{unit.structures.front()};
  CHECK(structure.metadata.entries.at("game.type") == "A\"B");
  CHECK(structure.metadata.entries.contains("game.tag"));

  REQUIRE(structure.properties.size() == 2);
  CHECK(structure.properties[0].default_qualifier == "Mode");
  CHECK(structure.properties[0].default_value == "Active");

  const auto& property{structure.properties[1]};
  CHECK(property.authoring.is_required);
  REQUIRE(property.type.constraints.size() == 1);
  CHECK(property.type.constraints.front().name == "max");
  CHECK(property.type.constraints.front().message.text == "Too large.");

  REQUIRE(property.guarded.size() == 1);
  const auto& guard{property.guarded.front()};
  CHECK(guard.condition.qualifier == "Mode");
  CHECK(guard.condition.value == "Active");
  REQUIRE(guard.constraints.size() == 1);
  const auto& constraint{guard.constraints.front()};
  CHECK(constraint.message.text == "Must be > 0");
  CHECK(constraint.message.key == "value.min");

  CHECK(
      kSource.substr(
          guard.condition.span.start.offset, guard.condition.span.length) ==
      "@when(mode == Mode.Active)");
  CHECK(
      kSource.substr(constraint.span.start.offset, constraint.span.length) ==
      "@positive");
  CHECK(
      kSource.substr(property.span.start.offset, property.span.length) ==
      "property f32 value = 2;");

  prism::Lexer index_lexer{kSource};
  prism::Parser index_parser{index_lexer};
  prism::DeclarationIndex index{};
  REQUIRE(index_parser.ParseDeclarationIndex(index, diagnostics));
  CHECK(index.declarations.size() == 4);
  CHECK(diagnostics.empty());
}

TEST_CASE(
    "Prism requires a message immediately after its constraint",
    "[prism][parser]") {
  for (
      const auto* source :
      {R"(struct S { @positive @required @message("bad") property f32 x; })",
       R"(struct S { @positive @meta("tag") @message("bad") property f32 x; })",
       R"(struct S { @positive @message("a") @message("b") property f32 x; })"}) {
    CAPTURE(source);
    prism::Lexer lexer{source};
    prism::Parser parser{lexer};
    prism::CompilationUnit unit{};
    std::vector<prism::Diagnostic> diagnostics{};
    CHECK_FALSE(parser.ParseCompilationUnit(unit, diagnostics));
    CHECK_FALSE(diagnostics.empty());

    prism::Lexer index_lexer{source};
    prism::Parser index_parser{index_lexer};
    prism::DeclarationIndex index{};
    diagnostics.clear();
    CHECK_FALSE(index_parser.ParseDeclarationIndex(index, diagnostics));
    CHECK_FALSE(diagnostics.empty());
  }
}

TEST_CASE("@when guards just the following constraint", "[prism][parser]") {
  constexpr std::string_view source{R"(
    struct Turret {
      @when(mode == Mode.Tracking) @positive @message("Enter a range.")
      @finite
      @when(!(mode != Mode.Fixed && (enabled || paused))) @required
      property f32 range = 0;
    }
  )"};
  prism::Lexer lexer{source};
  prism::Parser parser{lexer};
  prism::CompilationUnit unit{};
  std::vector<prism::Diagnostic> diagnostics{};
  REQUIRE(parser.ParseCompilationUnit(unit, diagnostics));

  const auto& field{unit.structures.at(0).properties.at(0)};
  REQUIRE(field.type.constraints.size() == 1);
  CHECK(field.type.constraints.front().name == "finite");
  CHECK_FALSE(field.authoring.is_required);
  REQUIRE(field.guarded.size() == 2);
  const auto& first{field.guarded.front()};
  CHECK(first.condition.property == "mode");
  CHECK(first.condition.qualifier == "Mode");
  CHECK(first.condition.value == "Tracking");
  CHECK_FALSE(first.condition.negated);
  REQUIRE(first.constraints.size() == 1);
  CHECK(first.constraints.front().name == "positive");
  CHECK(first.constraints.front().message.text == "Enter a range.");
  const auto& span{first.condition.span};
  CHECK(
      source.substr(span.start.offset, span.length) ==
      "@when(mode == Mode.Tracking)");
  const auto& group{field.guarded.back().condition};
  CHECK(group.negated);
  CHECK(group.kind == prism::ConditionKind::All);
  CHECK(group.operands.at(0).negated);
  CHECK(group.operands.at(1).kind == prism::ConditionKind::Any);
  CHECK(field.guarded.back().constraints.at(0).name == "required");

  prism::Lexer index_lexer{source};
  prism::Parser index_parser{index_lexer};
  prism::DeclarationIndex index{};
  REQUIRE(index_parser.ParseDeclarationIndex(index, diagnostics));
  CHECK(index.declarations.at(0).name == "Turret");
}

TEST_CASE(
    "Closing a @when block restores the property scope", "[prism][parser]") {
  constexpr std::string_view source{R"(
    struct S {
      @alias("speed")
      @when(active && !paused) {
        @required @message("Missing speed.")
        @positive @message("Too slow.", "speed.low")
      } @max(10)
      @when(paused) @zero @finite
      property f32 rate;
    }
  )"};
  prism::Lexer lexer{source};
  prism::Parser parser{lexer};
  prism::CompilationUnit unit{};
  std::vector<prism::Diagnostic> diagnostics{};
  REQUIRE(parser.ParseCompilationUnit(unit, diagnostics));

  const auto& field{unit.structures.at(0).properties.at(0)};
  REQUIRE(field.guarded.size() == 2);
  const auto& block{field.guarded.front()};
  REQUIRE(block.constraints.size() == 2);
  CHECK(block.condition.kind == prism::ConditionKind::All);
  CHECK(block.constraints[0].name == "required");
  CHECK(block.constraints[0].message.text == "Missing speed.");
  CHECK(block.constraints[1].name == "positive");
  CHECK(block.constraints[1].message.key == "speed.low");
  CHECK(field.guarded.back().constraints.at(0).name == "zero");

  CHECK_FALSE(field.authoring.is_required);
  REQUIRE(field.type.constraints.size() == 2);
  CHECK(field.type.constraints[0].name == "max");
  CHECK(field.type.constraints[1].name == "finite");

  prism::Lexer index_lexer{source};
  prism::Parser index_parser{index_lexer};
  prism::DeclarationIndex index{};
  REQUIRE(index_parser.ParseDeclarationIndex(index, diagnostics));
  CHECK(index.declarations.at(0).name == "S");
}

TEST_CASE("Both parser modes reject malformed guards", "[prism][parser]") {
  for (
      const auto* source :
      {"struct S { @when(x = 1) @positive property u8 n; }",
       "struct S { @when(x & y) @positive property u8 n; }",
       "struct S { @when(x | y) @positive property u8 n; }",
       "struct S { @when(x &&) @positive property u8 n; }",
       "struct S { @when(|| x) @positive property u8 n; }",
       "struct S { @when(x || !) @positive property u8 n; }",
       "struct S { @when(x && ()) @positive property u8 n; }",
       "struct S { @when((x || y) @positive property u8 n; }",
       "struct S { @when(x == y == 1) @positive property u8 n; }",
       "struct S { @when(x ==) @positive property u8 n; }",
       "struct S { @when(x == Mode.) @positive property u8 n; }",
       "struct S { @when(x != 0) property u8 n; }",
       "struct S { @when(x) {} property u8 n; }",
       "struct S { @when(x) { @positive property u8 n; }",
       "struct S { @when(x) { @when(y) {} } property u8 n; }",
       "struct S { @when(x) { @when(y) { @zero } property u8 n; }",
       R"(struct S { @when(x) { @when(y) { @zero } @message("x") } property u8 n; })",
       R"(struct S { @when(x) { @alias("a") } property u8 n; })",
       R"(struct S { @when(x) { @meta("m") } property u8 n; })",
       R"(struct S { @min(0) @when(x) { @message("x") } property u8 n; })",
       R"(struct S { @when(x) { @min(0) } @message("x") property u8 n; })",
       R"(struct S { @when(x) { @min(0) @message("x") @message("y") } property u8 n; })",
       "struct S { @when(x == 1) @when(y == 2) @positive property u8 n; }",
       R"(struct S { @when(x == 1) @alias("a") property u8 n; })",
       R"(struct S { @when(x == 1) @meta("x") property u8 n; })",
       R"(struct S { @when(x == 1) @message("x") property u8 n; })",
       "struct S { property List<@when(x == 1) @positive u8> values; }"}) {
    CAPTURE(source);
    prism::Lexer lexer{source};
    prism::Parser parser{lexer};
    prism::CompilationUnit unit{};
    std::vector<prism::Diagnostic> diagnostics{};
    CHECK_FALSE(parser.ParseCompilationUnit(unit, diagnostics));
    CHECK_FALSE(diagnostics.empty());

    prism::Lexer index_lexer{source};
    prism::Parser index_parser{index_lexer};
    prism::DeclarationIndex index{};
    diagnostics.clear();
    CHECK_FALSE(index_parser.ParseDeclarationIndex(index, diagnostics));
    CHECK_FALSE(diagnostics.empty());
  }
}

TEST_CASE(
    "Prism bounds group nesting independently of chain length",
    "[prism][parser]") {
  const auto parse{[](const std::string& guard) {
    const auto source{
        "struct S { @when(" + guard + ") @positive property u8 n; }"};
    prism::Lexer lexer{source};
    prism::Parser parser{lexer};
    prism::CompilationUnit unit{};
    std::vector<prism::Diagnostic> diagnostics{};
    return parser.ParseCompilationUnit(unit, diagnostics);
  }};

  CHECK_FALSE(parse(std::string(100, '(') + "x" + std::string(100, ')')));
  std::string chain{"x"};
  for (int i{0}; i < 100; ++i) chain += " || x";
  CHECK(parse(chain));
}

TEST_CASE(
    "Prism bounds nested @when blocks in both parser modes",
    "[prism][parser]") {
  constexpr auto limit{prism::kMaxConditionDepth};
  for (const auto depth : {limit, limit + 1}) {
    CAPTURE(depth);
    std::string source{"struct S { "};
    for (std::size_t i{0}; i < depth; ++i) source += "@when(x) { ";
    source += "@zero" + std::string(depth, '}') + " property u8 n; }";

    prism::Lexer lexer{source};
    prism::Parser parser{lexer};
    prism::CompilationUnit unit{};
    std::vector<prism::Diagnostic> diagnostics{};
    CHECK(parser.ParseCompilationUnit(unit, diagnostics) == (depth <= limit));

    prism::Lexer index_lexer{source};
    prism::Parser index_parser{index_lexer};
    prism::DeclarationIndex index{};
    diagnostics.clear();
    CHECK(
        index_parser.ParseDeclarationIndex(index, diagnostics) ==
        (depth <= limit));
  }
}
