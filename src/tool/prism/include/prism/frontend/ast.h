#ifndef PRISM_FRONTEND_AST_H_
#define PRISM_FRONTEND_AST_H_

#include "prism/core/vector.h"
#include "prism/frontend/source_location.h"

namespace prism {
struct PropertyDeclaration {
  StringView type;
  StringView name;
  SourceSpan span;
};

struct StructureDeclaration {
  StringView name;
  Vector<PropertyDeclaration> properties;
  SourceSpan span;
};

struct CompilationUnit {
  Vector<StructureDeclaration> structures;
};
}  // namespace prism

#endif  // PRISM_FRONTEND_AST_H_
