#ifndef PRISM_COMPILER_H_
#define PRISM_COMPILER_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace prism {
enum class Primitive {
  Bool, S8, S16, S32, S64, U8, U16, U32, U64, F32, F64
};

struct Field {
  Primitive type;
  std::string name;
};

struct Structure {
  std::string name;
  std::vector<Field> fields;
};

struct Diagnostic {
  std::size_t offset;
  std::string message;
};

struct CompileResult {
  std::vector<Structure> structures;
  std::vector<Diagnostic> diagnostics;

  [[nodiscard]] bool IsValid() const { return diagnostics.empty(); }
};

[[nodiscard]] CompileResult Compile(std::string_view source);
}  // namespace prism

#endif  // PRISM_COMPILER_H_
