// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_model_validation.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstdint>
#include <unordered_set>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_names.h"
#include "prism/ascii.h"
#include "prism/concatenate.h"

namespace prism {
namespace cpp_detail {
namespace {
bool ValidateIdentifier(const std::string& name, std::string& error) {
  if (IsCppIdentifier(name)) return true;
  error = Concatenate("unsupported C++ identifier: ", name);
  return false;
}

bool ValidateType(
    const TypeReference& type, const Structure& structure,
    const SemanticModel& model, const CppBindings& bindings);

bool ValidateIntegerArgument(
    const TypeReference& argument, PrimitiveType expected) {
  const auto* primitive{std::get_if<PrimitiveType>(&argument.definition)};
  if (!argument.value || !primitive || *primitive != expected) {
    return false;
  }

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
         CanRepresentInteger(
             expected, std::get<std::uint64_t>(*argument.value));
}

bool ValidateTypeArgument(
    const TypeReference& argument, const GenericParameter& parameter,
    const Structure& structure, const SemanticModel& model,
    const CppBindings& bindings) {
  if (parameter.value_type) {
    return ValidateIntegerArgument(argument, *parameter.value_type);
  }

  return !argument.value && ValidateType(argument, structure, model, bindings);
}

bool ValidateTypeArguments(
    const TypeReference& type, const DeclaredType& declared,
    const Structure& structure, const SemanticModel& model,
    const CppBindings& bindings) {
  if (type.arguments.size() != declared.type_parameters.size()) {
    return false;
  }

  for (std::size_t i{0}; i < type.arguments.size(); ++i) {
    if (!ValidateTypeArgument(
            type.arguments[i], declared.type_parameters[i], structure, model,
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

bool IsPriorLocalType(
    const DeclaredType& declared, const Structure& structure,
    const SemanticModel& model) {
  if (!declared.header_path.empty() ||
      declared.namespace_segments != model.namespace_segments) {
    return false;
  }

  if (declared.enumeration) {
    return std::ranges::find(model.enums, declared.name, &DeclaredType::name) !=
           model.enums.end();
  }

  // By-value dependencies must precede their users.
  for (const auto& dependency : model.structures) {
    if (&dependency == &structure) break;
    if (dependency.name == declared.name) return true;
  }

  return false;
}

bool ValidateType(
    const TypeReference& type, const Structure& structure,
    const SemanticModel& model, const CppBindings& bindings) {
  if (const auto* primitive{std::get_if<PrimitiveType>(&type.definition)}) {
    return type.arguments.empty() && bindings.types.contains(*primitive);
  }

  const auto& declared{std::get<DeclaredType>(type.definition)};
  if (!ValidateTypeArguments(type, declared, structure, model, bindings)) {
    return false;
  }

  if (declared.is_external) {
    if (declared.components) {
      for (const auto& member : declared.components->names) {
        if (!IsCppIdentifier(member)) return false;
      }
    }

    return bindings.native_types.contains(QualifiedName(declared));
  }

  return type.arguments.empty() &&
         (IsImportedType(declared, model) ||
          IsPriorLocalType(declared, structure, model));
}

bool ValidateTypeName(const std::string& name, std::string& error) {
  if (!ValidateIdentifier(name, error)) return false;

  if (name == "ValidatePrism" ||
      name == "ValidatePrismPresence" ||
      name == "GetPrismEnumName" ||
      name == "TryParsePrismEnum" ||
      name == "TryParsePrismFlag") {
    error = Concatenate("type name conflicts with generated ", name);
    return false;
  }

  return true;
}

// Unscoped enumerators and their bit type share the enclosing namespace.
// Check names introduced by the C++ backend before writing any output.
bool ValidateFlagNames(const SemanticModel& model, std::string& error) {
  std::unordered_set<std::string> names{};
  for (const auto& type : model.enums) {
    if (!type.enumeration || !type.enumeration->is_flags) continue;

    const auto bits{GenerateFlagBitsName(type.name)};
    if (!names.insert(bits).second) {
      error = Concatenate("duplicate generated flag type: ", bits);
      return false;
    }

    for (const auto& member : type.enumeration->members) {
      const auto name{Concatenate("k", bits, member.name)};
      if (!names.insert(name).second) {
        error = Concatenate("duplicate generated flag name: ", name);
        return false;
      }
    }
  }

  if (names.empty()) return true;

  const auto conflicts{[&](const auto& type) {
    if (!names.contains(type.name)) return false;
    error = Concatenate("type conflicts with generated flag name: ", type.name);
    return true;
  }};

  return std::ranges::none_of(model.enums, conflicts) &&
         std::ranges::none_of(model.structures, conflicts);
}

bool ValidateEnum(
    const DeclaredType& type, const CppBindings& bindings, std::string& error) {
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

  return true;
}

// Only the first type argument of a sequence denotes an iterable element.
// Other native arguments (e.g. a policy type) have no traversal contract.
bool ValidateConstraintBindings(
    const TypeReference& reference, const CppBindings& bindings,
    std::string& error, const std::vector<ConditionalRules>& groups = {}) {
  const auto* type{std::get_if<DeclaredType>(&reference.definition)};
  if (!type || !type->is_external) return true;

  const auto& binding{bindings.native_types.at(QualifiedName(*type))};
  const auto needs_bytes{[](const TypeConstraints& constraints) {
    const auto* length{std::get_if<LengthConstraints>(&constraints)};
    return length && length->max_length_bytes;
  }};
  if (binding.measure_method.empty() &&
      !binding.serialized_elements &&
      (needs_bytes(reference.constraints) ||
       std::ranges::any_of(
           groups, needs_bytes, &ConditionalRules::constraints))) {
    error = Concatenate(
        "missing byte measurement binding for ", QualifiedName(*type));
    return false;
  }

  for (std::size_t i{0}; i < reference.arguments.size(); ++i) {
    const auto& argument{reference.arguments[i]};
    if (binding.sequence && i == 0) {
      if (!ValidateConstraintBindings(argument, bindings, error)) return false;
    } else if (
        !std::holds_alternative<std::monostate>(argument.constraints) ||
        argument.HasConstrainedArguments()) {
      error = Concatenate(
          "no C++ sequence binding for argument ", std::to_string(i + 1),
          " of ", QualifiedName(*type));
      return false;
    }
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
      error = Concatenate("invalid C++ property: ", property.name);
      return false;
    }

    if (!ValidateConstraintBindings(
            property.type, bindings, error, property.conditional)) {
      if (property.type.HasConstrainedArguments()) {
        error = Concatenate(structure.name, ".", property.name, ": ", error);
      }
      return false;
    }
  }

  return true;
}

bool ValidateNativeTypes(
    const std::vector<DeclaredType>& types, const CppBindings& bindings,
    std::string& error) {
  for (const auto& type : types) {
    if (!type.is_external) continue;

    const auto name{QualifiedName(type)};

    const auto binding{bindings.native_types.find(name)};
    if (binding == bindings.native_types.end()) {
      error = Concatenate("missing native C++ binding: ", name);
      return false;
    }

    if (!IsCppIdentifier(binding->second.length_method)) {
      error = Concatenate("invalid C++ length method for ", name);
      return false;
    }

    const auto& native{binding->second};
    if (!native.measure_method.empty() &&
        !IsCppIdentifier(native.measure_method)) {
      error = Concatenate("invalid C++ measurement method for ", name);
      return false;
    }

    if (!native.validation_method.empty() &&
        !IsCppIdentifier(native.validation_method)) {
      error = Concatenate("invalid C++ validation method for ", name);
      return false;
    }

    if (native.serialized_elements && (!native.sequence ||
                                       !bindings.comet_reflection ||
                                       !native.measure_method.empty())) {
      error = Concatenate("invalid serialized_elements binding for ", name);
      return false;
    }

    if (binding->second.sequence &&
        (type.type_parameters.empty() || type.type_parameters[0].value_type)) {
      error = Concatenate("a C++ sequence requires an element type: ", name);
      return false;
    }
  }

  return true;
}

bool ValidateNativeConstants(
    const std::vector<DeclaredConstant>& constants, const CppBindings& bindings,
    std::string& error) {
  for (const auto& constant : constants) {
    const auto name{QualifiedName(constant)};

    if (!bindings.native_constants.contains(name)) {
      error = Concatenate("missing native C++ constant binding: ", name);
      return false;
    }
  }

  return true;
}

// Each line is emitted as a C++ line comment.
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

  /*
   * From:
   *
   * ```
   * // Copyright Example \
   * #ifndef GENERATED_H_
   * #define GENERATED_H_
   * ```
   *
   * compilers might generate:
   *
   * ```
   * // Copyright Example #ifndef GENERATED_H_
   * #define GENERATED_H_
   * ```
   *
   * Which would break the guard. Hence, we check a backslash here.
   */
  return last != '\\';
}
}  // namespace

bool ValidateModel(
    const SemanticModel& model, const CppBindings& bindings,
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

  if (!ValidateFlagNames(model, error)) return false;

  for (const auto& type : model.enums) {
    if (!ValidateEnum(type, bindings, error)) return false;
  }

  for (const auto& structure : model.structures) {
    if (!ValidateStructure(structure, model, bindings, error)) return false;
  }

  return true;
}
}  // namespace cpp_detail
}  // namespace prism
