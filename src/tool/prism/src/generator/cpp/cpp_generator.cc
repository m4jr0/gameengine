// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <limits>
#include <ostream>
#include <string_view>
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/cpp/cpp_generator.h"

namespace prism {
namespace {
bool IsCppIdentifier(std::string_view name) {
  if (name.empty() || name.front() == '_' ||
      name.find("__") != std::string_view::npos)
    return false;

  const auto is_letter = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  };

  if (!is_letter(name.front())) return false;

  for (const char c : name) {
    if (!is_letter(c) && !(c >= '0' && c <= '9') && c != '_') return false;
  }

  constexpr std::string_view reserved[]{
      "alignas",       "alignof",     "and",
      "and_eq",        "asm",         "auto",
      "bitand",        "bitor",       "bool",
      "break",         "case",        "catch",
      "char",          "char8_t",     "char16_t",
      "char32_t",      "class",       "compl",
      "concept",       "const",       "consteval",
      "constexpr",     "constinit",   "const_cast",
      "continue",      "co_await",    "co_return",
      "co_yield",      "decltype",    "default",
      "delete",        "do",          "double",
      "dynamic_cast",  "else",        "enum",
      "explicit",      "export",      "extern",
      "false",         "float",       "for",
      "friend",        "goto",        "if",
      "inline",        "int",         "long",
      "mutable",       "namespace",   "new",
      "noexcept",      "not",         "not_eq",
      "nullptr",       "operator",    "or",
      "or_eq",         "private",     "protected",
      "public",        "register",    "reinterpret_cast",
      "requires",      "return",      "short",
      "signed",        "sizeof",      "static",
      "static_assert", "static_cast", "struct",
      "switch",        "template",    "this",
      "thread_local",  "throw",       "true",
      "try",           "typedef",     "typeid",
      "typename",      "union",       "unsigned",
      "using",         "virtual",     "void",
      "volatile",      "wchar_t",     "while",
      "xor",           "xor_eq",      "import",
      "module",        "std"};

  for (const auto word : reserved) {
    if (name == word) return false;
  }

  return true;
}

const char* GetCppType(PrimitiveType type) {
  switch (type) {
    case PrimitiveType::kBool:
      return "bool";
    case PrimitiveType::kS8:
      return "s8";
    case PrimitiveType::kS16:
      return "s16";
    case PrimitiveType::kS32:
      return "s32";
    case PrimitiveType::kS64:
      return "s64";
    case PrimitiveType::kU8:
      return "u8";
    case PrimitiveType::kU16:
      return "u16";
    case PrimitiveType::kU32:
      return "u32";
    case PrimitiveType::kU64:
      return "u64";
    case PrimitiveType::kF32:
      return "f32";
    case PrimitiveType::kF64:
      return "f64";
  }

  return nullptr;
}

bool ValidateIdentifier(const std::string& name, std::string& error) {
  if (IsCppIdentifier(name)) return true;
  error = "Unsupported C++ identifier: " + name;
  return false;
}

bool ValidateStructure(const Structure& structure, const SemanticModel& model,
                       std::string& error) {
  if (!ValidateIdentifier(structure.name, error)) return false;

  if (model.namespace_segments.empty() && structure.name == "comet") {
    error = "Structure conflicts with Comet namespace";
    return false;
  }

  for (const auto& property : structure.properties) {
    if (!ValidateIdentifier(property.name, error)) return false;

    bool valid_type{false};
    if (const auto* primitive = std::get_if<PrimitiveType>(&property.type)) {
      valid_type = GetCppType(*primitive) != nullptr;
    } else if (const auto* declared = std::get_if<DeclaredType>(&property.type)) {
      // By-value dependencies must precede their users.
      for (const auto& dependency : model.structures) {
        if (&dependency == &structure) break;
        if (dependency.name == declared->name) valid_type = true;
      }
    }

    if (property.name == structure.name || !valid_type) {
      error = "Invalid C++ property: " + property.name;
      return false;
    }
  }

  return true;
}

bool ValidateModel(const SemanticModel& model, std::string& error) {
  for (const auto& segment : model.namespace_segments) {
    if (!ValidateIdentifier(segment, error)) return false;
  }

  for (const auto& structure : model.structures) {
    if (!ValidateStructure(structure, model, error))
      return false;
  }

  return true;
}

std::string MakeIncludeGuard(std::string_view path) {
  std::string guard{};
  for (const char c : path) {
    if (c >= 'a' && c <= 'z') {
      guard += static_cast<char>(c - 'a' + 'A');
    } else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
      guard += c;
    } else if (!guard.empty() && guard.back() != '_') {
      guard += '_';
    }
  }

  if (guard.empty() || (guard.front() >= '0' && guard.front() <= '9'))
    guard.insert(0, "PRISM_");
  if (guard.back() != '_') guard += '_';
  return guard;
}

void WriteHeader(std::string_view guard, std::ostream& output) {
  output << "// Generated by Prism. Do not edit.\n"
         << "#ifndef " << guard << '\n'
         << "#define " << guard << "\n\n"
         << "#include \"comet/core/essentials.h\"\n\n";
}

void WriteNamespaceOpening(const SemanticModel& model, std::ostream& output) {
  for (const auto& segment : model.namespace_segments) {
    output << "namespace " << segment << " {\n";
  }
}

void WriteNamespaceClosing(const SemanticModel& model, std::ostream& output) {
  for (auto it = model.namespace_segments.rbegin();
       it != model.namespace_segments.rend(); ++it) {
    output << "}  // namespace " << *it << '\n';
  }
}

template <typename T>
void WriteFloatingDefault(T value, std::ostream& output) {
  char buffer[128]{};
  const auto result{std::to_chars(buffer, buffer + sizeof(buffer), value)};

  if (result.ec != std::errc{}) {
    output.setstate(std::ios::failbit);
    return;
  }

  const std::string_view spelling{
      buffer, static_cast<std::size_t>(result.ptr - buffer)};

  output << spelling;
  if (spelling.find_first_of(".eE") == std::string_view::npos) output << ".0";
  if constexpr (std::is_same_v<T, float>) output << 'f';
}

void WriteSignedDefault(std::int64_t value, std::ostream& output) {
  if (value == std::numeric_limits<std::int64_t>::min()) {
    output << "(-9223372036854775807LL - 1LL)";
  } else {
    output << value << "LL";
  }
}

void WriteUnsignedDefault(std::uint64_t value, std::ostream& output) {
  output << value << "ULL";
}

void WriteBoolDefault(bool value, std::ostream& output) {
  output << (value ? "true" : "false");
}

void WriteDefault(const DefaultValue& value, std::ostream& output) {
  std::visit(
      [&output](const auto& literal) {
        using T = std::remove_cvref_t<decltype(literal)>;

        if constexpr (std::is_same_v<T, bool>) {
          WriteBoolDefault(literal, output);
        } else if constexpr (std::is_same_v<T, std::int64_t>) {
          WriteSignedDefault(literal, output);
        } else if constexpr (std::is_same_v<T, std::uint64_t>) {
          WriteUnsignedDefault(literal, output);
        } else if constexpr (std::is_floating_point_v<T>) {
          WriteFloatingDefault(literal, output);
        }
      },
      value);
}

void WriteProperty(const Property& property, bool in_comet,
                   const std::vector<std::string>& namespace_segments,
                   std::ostream& output) {
  output << "  ";

  if (const auto* primitive = std::get_if<PrimitiveType>(&property.type)) {
    if (!in_comet && *primitive != PrimitiveType::kBool) output << "::comet::";
    output << GetCppType(*primitive);
  } else {
    output << "::";
    for (const auto& segment : namespace_segments) output << segment << "::";
    output << std::get<DeclaredType>(property.type).name;
  }

  output << ' ' << property.name << '{';
  WriteDefault(property.default_value, output);
  output << "};\n";
}

void WriteStructure(const Structure& structure, bool in_comet,
                    const std::vector<std::string>& namespace_segments,
                    std::ostream& output) {
  output << "struct " << structure.name << " {\n";

  for (const auto& property : structure.properties) {
    WriteProperty(property, in_comet, namespace_segments, output);
  }

  output << "};\n";
}

void WriteStructures(const SemanticModel& model, std::ostream& output) {
  const bool in_comet{!model.namespace_segments.empty() &&
                      model.namespace_segments.front() == "comet"};
  bool first{true};

  for (const auto& structure : model.structures) {
    if (!first) output << '\n';
    WriteStructure(structure, in_comet, model.namespace_segments, output);
    first = false;
  }
}

bool CheckOutput(std::ostream& output, std::string& error) {
  if (output) return true;
  error = "Cannot write generated C++ code";
  return false;
}
}  // namespace

bool CppGenerator::Generate(const SemanticModel& model,
                            std::string_view header_path, std::ostream& output,
                            std::string& error) const {
  error.clear();
  if (!ValidateModel(model, error)) return false;

  const auto guard{MakeIncludeGuard(header_path)};
  WriteHeader(guard, output);
  WriteNamespaceOpening(model, output);
  WriteStructures(model, output);
  WriteNamespaceClosing(model, output);
  output << "\n#endif  // " << guard << '\n';

  return CheckOutput(output, error);
}
}  // namespace prism
