// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_detail.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"

namespace prism {
namespace cpp_detail {
bool IsCppIdentifier(std::string_view name) {
  if (!ascii::IsIdentifier(name) ||
      name.front() == '_' ||
      name.find("__") != std::string_view::npos)
    return false;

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

namespace {
bool ValidateIdentifier(const std::string& name, std::string& error) {
  if (IsCppIdentifier(name)) return true;
  error = "unsupported C++ identifier: " + name;
  return false;
}

bool ValidateType(const Type& type, const Structure& structure,
                  const SemanticModel& model, const CppBindings& bindings);

bool ValidateIntegerArgument(const TypeArgument& argument,
                             PrimitiveType expected) {
  const auto* primitive{std::get_if<PrimitiveType>(&argument.type)};
  if (!argument.value || !primitive || *primitive != expected) return false;

  if (const auto* integer{std::get_if<std::int64_t>(&*argument.value)}) {
    if (!IsSignedInteger(expected)) return false;

    // Compute the magnitude without overflowing the minimum signed integer.
    if (*integer < 0) {
      return CanRepresentNegativeInteger(
          expected, std::uint64_t{0} - static_cast<std::uint64_t>(*integer));
    }

    return CanRepresentInteger(expected, static_cast<std::uint64_t>(*integer));
  }

  return IsUnsignedInteger(expected) &&
         CanRepresentInteger(expected, std::get<std::uint64_t>(*argument.value));
}

bool ValidateTypeArgument(const TypeArgument& argument,
                          const GenericParameter& parameter,
                          const Structure& structure,
                          const SemanticModel& model,
                          const CppBindings& bindings) {
  if (parameter.value_type) {
    return ValidateIntegerArgument(argument, *parameter.value_type);
  }

  return !argument.value &&
         ValidateType(argument.type, structure, model, bindings);
}

bool ValidateTypeArguments(const DeclaredType& declared,
                           const Structure& structure,
                           const SemanticModel& model,
                           const CppBindings& bindings) {
  if (declared.type_arguments.size() != declared.type_parameters.size()) {
    return false;
  }

  for (std::size_t i{0}; i < declared.type_arguments.size(); ++i) {
    if (!ValidateTypeArgument(declared.type_arguments[i],
                              declared.type_parameters[i], structure, model,
                              bindings)) {
      return false;
    }
  }

  return true;
}

bool IsImportedType(const DeclaredType& declared, const SemanticModel& model) {
  if (declared.header_path.empty()) return false;

  for (const auto& imported : model.imports) {
    if (imported.name == declared.name &&
        imported.namespace_segments == declared.namespace_segments &&
        imported.header_path == declared.header_path) {
      return true;
    }
  }

  return false;
}

bool IsPriorLocalType(const DeclaredType& declared, const Structure& structure,
                      const SemanticModel& model) {
  if (!declared.header_path.empty() ||
      declared.namespace_segments != model.namespace_segments) {
    return false;
  }

  if (declared.enumeration) {
    for (const auto& type : model.enums)
      if (type.name == declared.name) return true;
    return false;
  }

  // By-value dependencies must precede their users.
  for (const auto& dependency : model.structures) {
    if (&dependency == &structure) break;
    if (dependency.name == declared.name) return true;
  }

  return false;
}

bool ValidateType(const Type& type, const Structure& structure,
                  const SemanticModel& model, const CppBindings& bindings) {
  if (const auto* primitive{std::get_if<PrimitiveType>(&type)}) {
    return bindings.types.contains(*primitive);
  }

  const auto& declared{std::get<DeclaredType>(type)};
  if (!ValidateTypeArguments(declared, structure, model, bindings)) return false;

  if (declared.is_external) {
    if (declared.components) {
      for (const auto& member : declared.components->names)
        if (!IsCppIdentifier(member)) return false;
    }
    return bindings.native_types.contains(QualifiedName(declared));
  }

  return declared.type_arguments.empty() &&
         (IsImportedType(declared, model) ||
          IsPriorLocalType(declared, structure, model));
}

bool ValidateTypeName(const std::string& name, std::string& error) {
  if (!ValidateIdentifier(name, error)) return false;
  if (name == "ValidatePrism" ||
      name == "GetPrismEnumName" ||
      name == "TryParsePrismEnum") {
    error = "type name conflicts with generated " + name;
    return false;
  }
  return true;
}

bool ValidateStructure(
    const Structure& structure, const SemanticModel& model,
    const CppBindings& bindings, std::string& error) {
  if (!ValidateTypeName(structure.name, error)) return false;

  for (const auto& property : structure.properties) {
    if (!property.authoring.alias.empty() &&
        !PropertyAuthoring::IsValidAlias(property.authoring.alias)) {
      error = "invalid property alias";
      return false;
    }
    if (!ValidateIdentifier(property.name, error)) return false;

    if (property.name == structure.name ||
        !ValidateType(property.type, structure, model, bindings)) {
      error = "invalid C++ property: " + property.name;
      return false;
    }
  }

  return true;
}
bool ValidateNativeTypes(const std::vector<DeclaredType>& types,
                         const CppBindings& bindings, std::string& error) {
  for (const auto& type : types) {
    if (!type.is_external) continue;
    const auto name{QualifiedName(type)};

    const auto binding{bindings.native_types.find(name)};
    if (binding == bindings.native_types.end()) {
      error = "missing native C++ binding: " + name;
      return false;
    }
    if (!IsCppIdentifier(binding->second.length_method)) {
      error = "invalid C++ length method for " + name;
      return false;
    }
    if (binding->second.sequence &&
        (type.type_parameters.empty() || type.type_parameters[0].value_type)) {
      error = "a C++ sequence requires an element type: " + name;
      return false;
    }
  }

  return true;
}

bool ValidateNativeConstants(const std::vector<DeclaredConstant>& constants,
                             const CppBindings& bindings, std::string& error) {
  for (const auto& constant : constants) {
    const auto name{QualifiedName(constant)};

    if (!bindings.native_constants.contains(name)) {
      error = "missing native C++ constant binding: " + name;
      return false;
    }
  }

  return true;
}

// Each line is emitted as a C++ line comment. A trailing backslash would
// splice the next line into the comment before the compiler sees it.
bool IsValidLicense(std::string_view license) {
  char last{' '};
  for (const char c : license) {
    if (c == '\n') {
      if (last == '\\') return false;
      last = ' ';
    } else if (ascii::IsControl(c)) {
      return false;
    } else if (c != ' ') {
      last = c;
    }
  }
  return last != '\\';
}
}  // namespace

bool ValidateModel(const SemanticModel& model, const CppBindings& bindings,
                   std::string& error) {
  if (!IsValidLicense(bindings.license)) {
    error = "invalid character in C++ license header";
    return false;
  }

  for (const auto& segment : model.namespace_segments) {
    if (!ValidateIdentifier(segment, error)) return false;
  }

  if (!ValidateNativeTypes(model.imports, bindings, error) ||
      !ValidateNativeTypes(model.external_types, bindings, error) ||
      !ValidateNativeConstants(model.external_constants, bindings, error) ||
      !ValidateNativeConstants(model.imported_constants, bindings, error)) {
    return false;
  }

  for (const auto& type : model.enums) {
    if (!ValidateTypeName(type.name, error)) return false;
    if (!type.enumeration ||
        !bindings.types.contains(type.enumeration->underlying)) {
      error = "missing enum storage binding";
      return false;
    }
    for (const auto& member : type.enumeration->members) {
      if (!ValidateIdentifier(member.name, error)) return false;
      if (!member.alias.empty() &&
          !PropertyAuthoring::IsValidAlias(member.alias)) {
        error = "invalid enum alias";
        return false;
      }
    }
  }

  for (const auto& structure : model.structures) {
    if (!ValidateStructure(structure, model, bindings, error)) return false;
  }

  return true;
}

}  // namespace cpp_detail
}  // namespace prism
