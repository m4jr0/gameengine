// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// External. ///////////////////////////////////////////////////////////////////
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_detail.h"
namespace prism {
namespace cpp_detail {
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
  error = "unsupported C++ identifier: " + name;
  return false;
}

bool ValidateType(const Type& type, const Structure& structure,
                  const SemanticModel& model, const CppBindings& bindings);

bool ValidateTypeArgument(const TypeArgument& argument,
                          const GenericParameter& parameter,
                          const Structure& structure,
                          const SemanticModel& model,
                          const CppBindings& bindings) {
  if (argument.value.has_value() != parameter.value_type.has_value()) {
    return false;
  }

  if (argument.value) {
    const auto* primitive{std::get_if<PrimitiveType>(&argument.type)};
    if (!primitive || *primitive != *parameter.value_type) return false;

    const bool valid{std::visit(
        [&](const auto integer) {
          using T = decltype(integer);
          if constexpr (std::is_signed_v<T>) {
            if (!IsSignedInteger(*primitive)) return false;

            return integer < 0
                       ? CanRepresentNegativeInteger(
                             *primitive,
                             std::uint64_t{0} -
                                 static_cast<std::uint64_t>(integer))
                       : CanRepresentInteger(
                             *primitive, static_cast<std::uint64_t>(integer));
          } else {
            return IsUnsignedInteger(*primitive) &&
                   CanRepresentInteger(*primitive, integer);
          }
        },
        *argument.value)};

    if (!valid) return false;
  } else if (!ValidateType(argument.type, structure, model, bindings)) {
    return false;
  }

  return true;
}

bool ValidateType(const Type& type, const Structure& structure,
                  const SemanticModel& model, const CppBindings& bindings) {
  if (const auto* primitive{std::get_if<PrimitiveType>(&type)}) {
    return bindings.types.contains(*primitive);
  }

  const auto& declared{std::get<DeclaredType>(type)};
  if (declared.type_arguments.size() != declared.type_parameters.size()) {
    return false;
  }

  for (std::size_t i{0}; i < declared.type_arguments.size(); ++i) {
    const auto& argument{declared.type_arguments[i]};
    const auto& parameter{declared.type_parameters[i]};
    if (!ValidateTypeArgument(argument, parameter, structure, model,
                              bindings)) {
      return false;
    }
  }

  if (declared.is_external) {
    return bindings.native_types.contains(QualifiedName(declared));
  }

  if (!declared.type_arguments.empty()) return false;

  for (const auto& imported : model.imports) {
    if (imported.name == declared.name &&
        imported.namespace_segments == declared.namespace_segments &&
        imported.header_path == declared.header_path &&
        !imported.header_path.empty()) {
      return true;
    }
  }

  // By-value dependencies must precede their users.
  for (const auto& dependency : model.structures) {
    if (&dependency == &structure) break;
    if (dependency.name == declared.name && declared.header_path.empty() &&
        declared.namespace_segments == model.namespace_segments) {
      return true;
    }
  }

  return false;
}

bool ValidateStructure(const Structure& structure, const SemanticModel& model,
                       const CppBindings& bindings, std::string& error) {
  if (!ValidateIdentifier(structure.name, error)) return false;

  for (const auto& property : structure.properties) {
    if (!ValidateIdentifier(property.name, error)) return false;

    if (property.name == structure.name ||
        !ValidateType(property.type, structure, model, bindings)) {
      error = "invalid C++ property: " + property.name;
      return false;
    }
  }

  return true;
}
}  // namespace

bool ValidateModel(const SemanticModel& model, const CppBindings& bindings,
                   std::string& error) {
  for (const auto& segment : model.namespace_segments) {
    if (!ValidateIdentifier(segment, error)) return false;
  }

  const auto validate_types{[&](const auto& types) {
    for (const auto& type : types) {
      if (!type.is_external) continue;
      const auto name{QualifiedName(type)};

      if (!bindings.native_types.contains(name)) {
        error = "missing native C++ binding: " + name;
        return false;
      }
    }

    return true;
  }};

  const auto validate_constants{[&](const auto& constants) {
    for (const auto& constant : constants) {
      const auto name{QualifiedName(DeclaredType{
          .name = constant.name,
          .namespace_segments = constant.namespace_segments,
      })};

      if (!bindings.native_constants.contains(name)) {
        error = "missing native C++ constant binding: " + name;
        return false;
      }
    }

    return true;
  }};

  if (!validate_types(model.imports) || !validate_types(model.external_types) ||
      !validate_constants(model.external_constants) ||
      !validate_constants(model.imported_constants)) {
    return false;
  }

  for (const auto& structure : model.structures) {
    if (!ValidateStructure(structure, model, bindings, error)) return false;
  }

  return true;
}

}  // namespace cpp_detail
}  // namespace prism
