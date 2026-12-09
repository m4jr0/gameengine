#ifndef PRISM_FRONTEND_AST_H_
#define PRISM_FRONTEND_AST_H_

#include <vector>
#include <string_view>

#include "prism/frontend/source_location.h"

namespace prism {
struct PropertyDeclaration {
  std::string_view type;
  std::string_view name;
  SourceSpan span;
};

struct StructureDeclaration {
  std::string_view name;
  std::vector<PropertyDeclaration> properties;
  SourceSpan span;
};

struct CompilationUnit {
  std::vector<StructureDeclaration> structures;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_AST_H_
