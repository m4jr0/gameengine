// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <catch2/catch_test_macros.hpp>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"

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
