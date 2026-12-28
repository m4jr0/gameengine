// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_PARSER_H_
#define PRISM_FRONTEND_PARSER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/frontend/ast.h"
#include "prism/frontend/diagnostic.h"
#include "prism/frontend/lexer.h"

namespace prism {
class Parser {
 public:
  explicit Parser(Lexer& lexer);

  bool ParseCompilationUnit(CompilationUnit& unit,
                            std::vector<Diagnostic>& diagnostics);

  bool ParseDeclarationIndex(DeclarationIndex& index,
                             std::vector<Diagnostic>& diagnostics);

 private:
  enum class Mode { kFull, kDeclarations };

  bool ParseUnit(CompilationUnit& unit, std::vector<Diagnostic>& diagnostics);

  void Advance();

  [[nodiscard]] bool Check(TokenType type) const;
  bool Match(TokenType type);
  bool Expect(TokenType type, const char* message,
              std::vector<Diagnostic>& diagnostics);

  bool ParseQualifiedName(std::vector<std::string_view>& segments,
                          const char* message,
                          std::vector<Diagnostic>& diagnostics);
  bool ParseNamespace(CompilationUnit& unit,
                      std::vector<Diagnostic>& diagnostics);
  bool ParseImports(CompilationUnit& unit,
                    std::vector<Diagnostic>& diagnostics);
  bool ParseExternalConstant(CompilationUnit& unit,
                             std::vector<Diagnostic>& diagnostics);
  bool ParseIdentifierList(
      std::vector<std::string_view>& parameters,
      std::vector<Diagnostic>& diagnostics);
  bool ParseConstructorArguments(PropertyDeclaration& property,
                                 std::vector<Diagnostic>& diagnostics);
  bool ParseGenericParameters(ExternalTypeDeclaration& declaration,
                              std::vector<Diagnostic>& diagnostics);
  bool ParseExternalType(CompilationUnit& unit,
                         std::vector<Diagnostic>& diagnostics);
  bool ParseDeclarations(CompilationUnit& unit,
                         std::vector<Diagnostic>& diagnostics);
  bool ParseAlias(std::string& alias, std::vector<Diagnostic>& diagnostics);
  bool ParseEnum(
      EnumDeclaration& declaration, std::vector<Diagnostic>& diagnostics);
  bool ParseMetadata(
      RecordMetadata& metadata, std::vector<Diagnostic>& diagnostics);
  bool ParseStructure(StructureDeclaration& structure,
                      std::vector<Diagnostic>& diagnostics);
  bool ParseTypeExpression(TypeExpression& type,
                           std::vector<Diagnostic>& diagnostics);
  bool ParseString(std::string& value, std::vector<Diagnostic>& diagnostics);
  bool ParseAuthoring(
      PropertyAuthoring& authoring, std::vector<Diagnostic>& diagnostics);
  bool ParseMessage(
      PropertyDeclaration& property, std::vector<Diagnostic>& diagnostics);
  bool ParseAnnotation(PropertyDeclaration& property,
                       std::vector<Diagnostic>& diagnostics);
  bool ParseProperty(PropertyDeclaration& property,
                     std::vector<Diagnostic>& diagnostics);

  bool Error(const char* message, std::vector<Diagnostic>& diagnostics);

  Lexer& lexer_;
  Token current_{};
  Token previous_{};
  Mode mode_{Mode::kFull};
};
}  // namespace prism

#endif  // PRISM_FRONTEND_PARSER_H_
