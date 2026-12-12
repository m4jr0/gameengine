// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <limits>
#include <ostream>
#include <set>
#include <string_view>
#include <type_traits>
#include <utility>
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

bool ValidateIdentifier(const std::string& name, std::string& error) {
  if (IsCppIdentifier(name)) return true;
  error = "Unsupported C++ identifier: " + name;
  return false;
}

std::string QualifiedName(const DeclaredType& type) {
  std::string name;
  for (const auto& segment : type.namespace_segments) {
    name += segment;
    name += '.';
  }
  return name + type.name;
}

bool ValidateStructure(const Structure& structure, const SemanticModel& model,
                       const CppBindings& bindings, std::string& error) {
  if (!ValidateIdentifier(structure.name, error)) return false;

  for (const auto& property : structure.properties) {
    if (!ValidateIdentifier(property.name, error)) return false;

    bool valid_type{false};
    if (const auto* primitive = std::get_if<PrimitiveType>(&property.type)) {
      valid_type = bindings.types.contains(*primitive);
    } else if (const auto* declared =
                   std::get_if<DeclaredType>(&property.type)) {
      if (declared->is_external) {
        valid_type = bindings.native_types.contains(QualifiedName(*declared));
      } else {
        for (const auto& imported : model.imports) {
          if (imported.name == declared->name &&
              imported.namespace_segments == declared->namespace_segments &&
              imported.header_path == declared->header_path &&
              !imported.header_path.empty())
            valid_type = true;
        }
        // By-value dependencies must precede their users.
        for (const auto& dependency : model.structures) {
          if (&dependency == &structure) break;
          if (dependency.name == declared->name &&
              declared->header_path.empty())
            valid_type = true;
        }
      }
    }

    if (property.name == structure.name || !valid_type) {
      error = "Invalid C++ property: " + property.name;
      return false;
    }
  }

  return true;
}

bool ValidateModel(const SemanticModel& model, const CppBindings& bindings,
                   std::string& error) {
  for (const auto& segment : model.namespace_segments) {
    if (!ValidateIdentifier(segment, error)) return false;
  }

  for (const auto* types : {&model.imports, &model.external_types}) {
    for (const auto& type : *types) {
      if (type.is_external &&
          !bindings.native_types.contains(QualifiedName(type))) {
        error = "Missing native C++ binding: " + QualifiedName(type);
        return false;
      }
    }
  }
  for (const auto& structure : model.structures) {
    if (!ValidateStructure(structure, model, bindings, error)) return false;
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

void WriteHeader(std::string_view guard, const CppBindings& bindings,
                 std::ostream& output) {
  output << "// Generated by Prism. Do not edit.\n"
         << "#ifndef " << guard << '\n'
         << "#define " << guard << "\n\n";
  for (const auto& include : bindings.includes)
    output << "#include " << include << '\n';
  if (!bindings.includes.empty()) output << '\n';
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

void WriteProperty(const Property& property, const CppBindings& bindings,
                   std::ostream& output) {
  output << "  ";

  if (const auto* primitive = std::get_if<PrimitiveType>(&property.type)) {
    output << bindings.types.at(*primitive);
  } else if (const auto& declared = std::get<DeclaredType>(property.type);
             declared.is_external) {
    output << bindings.native_types.at(QualifiedName(declared)).type;
  } else {
    output << "::";
    for (const auto& segment :
         std::get<DeclaredType>(property.type).namespace_segments)
      output << segment << "::";
    output << std::get<DeclaredType>(property.type).name;
  }

  output << ' ' << property.name << '{';
  WriteDefault(property.default_value, output);
  output << "};\n";
}

void WriteStructure(const Structure& structure, const CppBindings& bindings,
                    std::ostream& output) {
  output << "struct " << structure.name << " {\n";

  for (const auto& property : structure.properties) {
    WriteProperty(property, bindings, output);
  }

  output << "};\n";
}

void WriteStructures(const SemanticModel& model, const CppBindings& bindings,
                     std::ostream& output) {
  bool first{true};

  for (const auto& structure : model.structures) {
    if (!first) output << '\n';
    WriteStructure(structure, bindings, output);
    first = false;
  }
}

bool CheckOutput(std::ostream& output, std::string& error) {
  if (output) return true;
  error = "Cannot write generated C++ code";
  return false;
}
}  // namespace

CppBindings CppBindings::Standard() {
  using T = PrimitiveType;
  return {{{T::kBool, "bool"},
           {T::kS8, "::std::int8_t"},
           {T::kS16, "::std::int16_t"},
           {T::kS32, "::std::int32_t"},
           {T::kS64, "::std::int64_t"},
           {T::kU8, "::std::uint8_t"},
           {T::kU16, "::std::uint16_t"},
           {T::kU32, "::std::uint32_t"},
           {T::kU64, "::std::uint64_t"},
           {T::kF32, "float"},
           {T::kF64, "double"}},
          {"<cstdint>"}};
}

CppGenerator::CppGenerator(CppBindings bindings)
    : bindings_{std::move(bindings)} {}

bool CppGenerator::Generate(const SemanticModel& model,
                            std::string_view header_path, std::ostream& output,
                            std::string& error) const {
  error.clear();

  if (!ValidateModel(model, bindings_, error)) return false;

  const auto guard{MakeIncludeGuard(header_path)};
  WriteHeader(guard, bindings_, output);
  std::set<std::string> headers;

  for (const auto* types : {&model.imports, &model.external_types}) {
    for (const auto& type : *types) {
      if (type.is_external) {
        headers.insert(bindings_.native_types.at(QualifiedName(type)).include);
      } else {
        headers.insert(type.header_path);
      }
    }
  }

  for (const auto& header : headers) {
    output << "#include \"" << header << "\"\n";
  }

  if (!headers.empty()) output << '\n';

  WriteNamespaceOpening(model, output);
  WriteStructures(model, bindings_, output);
  WriteNamespaceClosing(model, output);
  output << "\n#endif  // " << guard << '\n';

  return CheckOutput(output, error);
}
}  // namespace prism
