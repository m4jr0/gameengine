// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Tested. /////////////////////////////////////////////////////////////////////
#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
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

TEST_CASE("Prism parser rejects malformed type expressions",
          "[prism][parser]") {
  for (const auto* source : {"struct Foo { property Array<> values; }",
                             "struct Foo { property Array<u32,> values; }",
                             "struct Foo { property Array<u32 values; }"}) {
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
