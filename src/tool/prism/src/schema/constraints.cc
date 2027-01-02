// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "decode.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/concatenate.h"
#include "prism/schema/format.h"

namespace prism {
namespace schema {
namespace detail {
namespace {
// A localization key is meaningful only alongside a message.
bool IsMessageField(std::string_view key) {
  return key == keys::kMessage || key == keys::kKey;
}

ConstraintMessage DecodeMessage(const Json& rule) {
  ConstraintMessage message{.text = Text(rule.at(keys::kMessage))};
  if (rule.contains(keys::kKey)) {
    message.key = Text(rule.at(keys::kKey));
    if (message.key.empty()) {
      throw std::runtime_error("empty message key");
    }
  }

  if (!message.IsValid()) {
    throw std::runtime_error("invalid validation message or key");
  }

  return message;
}

const Json& DecodeRule(const Json& rule, ConstraintMessage& message) {
  if (!rule.is_object()) return rule;

  for (const auto& [key, value] : rule.items()) {
    if (key != keys::kValue && !IsMessageField(key)) {
      throw std::runtime_error("unexpected validation message field");
    }
  }

  message = DecodeMessage(rule);
  return rule.at(keys::kValue);
}

PrimitiveType GetNumericType(const Type& type) {
  if (type.components) return type.components->type;

  if (type.primitive && IsNumericType(*type.primitive)) {
    return *type.primitive;
  }

  throw std::runtime_error(
      Concatenate("constraints unsupported for ", type.name));
}

[[noreturn]] void InvalidNumericConstraint(std::string_view key) {
  throw std::runtime_error(Concatenate("invalid numeric constraint ", key));
}

template <typename T>
void DecodeMinimum(
    std::string_view key, const Json& value, PrimitiveType type,
    NumericConstraints<T>& bounds) {
  if (bounds.minimum) {
    InvalidNumericConstraint(key);
  }

  bounds.exclusive_min = key == keys::kExclusiveMin;
  bounds.minimum = std::get<T>(
      DecodeLiteral(DecodeRule(value, bounds.minimum_message), type));
}

template <typename T>
void DecodeMaximum(
    std::string_view key, const Json& value, PrimitiveType type,
    NumericConstraints<T>& bounds) {
  if (bounds.maximum) {
    InvalidNumericConstraint(key);
  }

  bounds.exclusive_max = key == keys::kExclusiveMax;
  bounds.maximum = std::get<T>(
      DecodeLiteral(DecodeRule(value, bounds.maximum_message), type));
}

template <typename T>
void DecodeFinite(
    const Json& value, PrimitiveType type, NumericConstraints<T>& bounds) {
  if (!IsFloatingPoint(type) ||
      DecodeRule(value, bounds.finite_message) != true) {
    InvalidNumericConstraint(keys::kFinite);
  }

  bounds.finite = true;
}

template <typename T>
void DecodeExclusions(
    const Json& values, PrimitiveType type, NumericConstraints<T>& bounds) {
  if (!values.is_array() || values.empty()) {
    InvalidNumericConstraint(keys::kNotEqual);
  }

  for (const auto& item : values) {
    ConstraintMessage message{};
    const auto value{
        std::get<T>(DecodeLiteral(DecodeRule(item, message), type))};
    if (!bounds.exclusions.emplace(value, std::move(message)).second) {
      InvalidNumericConstraint(keys::kNotEqual);
    }
  }
}

template <typename T>
NumericConstraints<T> DecodeBounds(const Json& rules, PrimitiveType type) {
  NumericConstraints<T> bounds{};

  for (const auto& [key, value] : rules.items()) {
    // The registry resolves these after all sibling types are known.
    if (key == keys::kRelations || key == keys::kWhen) continue;

    if (key == keys::kMin || key == keys::kExclusiveMin) {
      DecodeMinimum(key, value, type, bounds);
    } else if (key == keys::kMax || key == keys::kExclusiveMax) {
      DecodeMaximum(key, value, type, bounds);
    } else if (key == keys::kFinite) {
      DecodeFinite(value, type, bounds);
    } else if (key == keys::kEqual) {
      bounds.equal = std::get<T>(
          DecodeLiteral(DecodeRule(value, bounds.equal_message), type));
    } else if (key == keys::kNotEqual) {
      DecodeExclusions(value, type, bounds);
    } else {
      InvalidNumericConstraint(key);
    }
  }

  if (!bounds.IsSatisfiable(type)) {
    throw std::runtime_error("validation bounds admit no representable value");
  }

  return bounds;
}

LengthConstraints DecodeLength(const Json& rules) {
  LengthConstraints length{};
  for (const auto& [key, value] : rules.items()) {
    // The registry resolves these after all sibling types are known.
    if (key == keys::kRelations || key == keys::kWhen) continue;

    if (key == keys::kNonempty &&
        DecodeRule(value, length.nonempty_message) == true) {
      length.nonempty = true;
    } else if (key == keys::kMaxLength || key == keys::kMaxLengthBytes) {
      const bool bytes{key == keys::kMaxLengthBytes};
      auto& message{
          bytes ? length.max_length_bytes_message : length.max_length_message};
      const auto& count{DecodeRule(value, message)};
      if (!count.is_number_unsigned()) {
        throw std::runtime_error(Concatenate("invalid ", key));
      }

      auto& limit{bytes ? length.max_length_bytes : length.max_length};
      limit = count.get<std::uint64_t>();
    } else {
      throw std::runtime_error(Concatenate("invalid length constraint ", key));
    }
  }

  if (length.nonempty && length.max_length == 0) {
    throw std::runtime_error("nonempty conflicts with max_length of zero");
  }

  return length;
}

template <typename T>
void CheckBounds(
    const NumericConstraints<T>& bounds, const PrimitiveValue& value) {
  const auto* number{std::get_if<T>(&value)};
  if (!number) {
    throw std::runtime_error("incorrect numeric type");
  }

  if constexpr (std::is_floating_point_v<T>) {
    if (bounds.finite && !std::isfinite(*number)) {
      throw ConstraintError(
          {ValidationRule::Finite, *number}, bounds.finite_message);
    }
  }

  // Positive comparisons also reject NaN for one-sided bounds.
  if (!bounds.AcceptsMinimum(*number)) {
    throw ConstraintError(
        {bounds.exclusive_min ? ValidationRule::ExclusiveMinimum
                              : ValidationRule::Minimum,
         *number, *bounds.minimum},
        bounds.minimum_message);
  }

  if (!bounds.AcceptsMaximum(*number)) {
    throw ConstraintError(
        {bounds.exclusive_max ? ValidationRule::ExclusiveMaximum
                              : ValidationRule::Maximum,
         *number, *bounds.maximum},
        bounds.maximum_message);
  }

  if (bounds.equal && *number != *bounds.equal) {
    throw ConstraintError(
        {ValidationRule::Equal, *number, *bounds.equal}, bounds.equal_message);
  }

  for (const auto& [excluded, message] : bounds.exclusions) {
    if (!SatisfiesNotEqual(*number, excluded)) {
      throw ConstraintError(
          {ValidationRule::NotEqual, *number, excluded}, message);
    }
  }
}

std::string Describe(
    const Violation& violation, const ConstraintMessage& custom) {
  if (!custom.text.empty()) return custom.text;

  char message[kValidationMessageCapacity]{};
  const auto size{violation.Format(message, sizeof(message))};
  return {message, size};
}
}  // namespace

ConstraintError::ConstraintError(
    Violation failure, const ConstraintMessage& message)
    : std::runtime_error{Describe(failure, message)}, violation{failure} {
  violation.SetMessage(message.text, message.key);
}

TypeConstraints DecodeConstraints(const Json& rules, const Type& type) {
  if (!rules.is_object() || rules.empty()) {
    throw std::runtime_error("expected a nonempty constraints object");
  }

  if (rules.size() ==
      rules.count(keys::kRelations) + rules.count(keys::kWhen)) {
    return {};
  }

  if (type.is_sized) {
    return DecodeLength(rules);
  }

  const auto primitive{GetNumericType(type)};

  if (IsSignedInteger(primitive)) {
    return DecodeBounds<std::int64_t>(rules, primitive);
  }

  if (IsUnsignedInteger(primitive)) {
    return DecodeBounds<std::uint64_t>(rules, primitive);
  }

  if (primitive == PrimitiveType::kF32) {
    return DecodeBounds<float>(rules, primitive);
  }

  return DecodeBounds<double>(rules, primitive);
}

namespace {
// Validate fields by name. An unknown field cannot stand in for a missing
// trigger, and ordinary comparisons never take an "equals" argument.
void ValidateRelationFields(
    const Json& item, const PropertyRelation& relation) {
  if (item.contains(keys::kEquals) != relation.IsConditional() ||
      item.contains(keys::kExpected) != relation.ChecksEquality() ||
      (item.contains(keys::kKey) && !item.contains(keys::kMessage))) {
    throw std::runtime_error("invalid comparison arguments");
  }

  for (const auto& [key, value] : item.items()) {
    if (key != keys::kRule &&
        key != keys::kProperty &&
        key != keys::kExpected &&
        key != keys::kEquals &&
        !IsMessageField(key)) {
      throw std::runtime_error("invalid comparison arguments");
    }
  }
}

const Property& ResolveSibling(
    const Type& record, const Property& field,
    const PropertyRelation& relation) {
  const auto* other{record.FindProperty(relation.other)};
  if (!relation.kind || !other || other == &field) {
    throw std::runtime_error("invalid property comparison");
  }

  return *other;
}

PrimitiveType ResolveTarget(
    const Type& source, const Type& reference,
    const PropertyRelation& relation) {
  auto target{reference.primitive};
  if (relation.IsConditional() && reference.enumeration) {
    target = reference.enumeration->underlying;
  }

  const auto* primitive{source.primitive ? &*source.primitive : nullptr};
  if (!target || !relation.AcceptsTypes(primitive, source.is_sized, *target)) {
    throw std::runtime_error("incompatible property comparison types");
  }

  return *target;
}

void DecodeRelationArguments(
    const Json& item, const Type& source, const Type& reference,
    PropertyRelation& relation) {
  const auto target{ResolveTarget(source, reference, relation)};
  ValidateRelationFields(item, relation);
  if (item.contains(keys::kMessage)) {
    relation.message = DecodeMessage(item);
  }

  if (!relation.IsConditional()) return;
  if (relation.ChecksEquality()) {
    relation.expected =
        DecodeLiteral(item.at(keys::kExpected), *source.primitive);
  }
  relation.trigger = DecodeLiteral(item.at(keys::kEquals), target);
  if (reference.enumeration &&
      !reference.enumeration->FindValue(relation.trigger)) {
    throw std::runtime_error("invalid enum condition");
  }
}

void CheckRelationConflicts(
    const Property& field, const PropertyRelation& relation) {
  if (relation.ConflictsWith(
          field.type.constraints, field.authoring.is_required,
          field.type.definition->primitive ? &*field.type.definition->primitive
                                           : nullptr)) {
    throw std::runtime_error("conflicting property constraint");
  }

  for (const auto& prior : field.relations) {
    if (relation.ConflictsWith(prior)) {
      throw std::runtime_error("duplicate or conflicting property comparison");
    }
  }
}

void CheckRelationDefaults(
    const Property& field, const Property& other,
    const PropertyRelation& relation) {
  // Presence requires the authored keys. Constants and constructors also
  // have no primitive value to compare at schema load time.
  if (relation.ChecksPresence()) return;

  const auto* value{std::get_if<PrimitiveValue>(&field.default_value)};
  const auto* reference{std::get_if<PrimitiveValue>(&other.default_value)};
  if (!value || !reference) {
    return;
  }

  if (!relation.Accepts(*value, *reference)) {
    throw std::runtime_error("defaults violate property comparison");
  }
}

PropertyRelation DecodeRelation(
    const Json& item, const Type& record, const Property& field,
    bool check_defaults) {
  PropertyRelation relation{
      .kind = FindRelation(Text(item.at(keys::kRule))),
      .other = Text(item.at(keys::kProperty)),
  };

  const auto& other{ResolveSibling(record, field, relation)};
  DecodeRelationArguments(
      item, *field.type.definition, *other.type.definition, relation);
  CheckRelationConflicts(field, relation);
  if (check_defaults) CheckRelationDefaults(field, other, relation);
  return relation;
}
void DecodeComparisons(
    const Json& rules, const Type& record, Property& field,
    ConditionalRules* group = nullptr, bool active = true) {
  if (!rules.contains(keys::kRelations)) return;
  const auto& relations{Array(rules, keys::kRelations)};
  if (relations.empty()) {
    throw std::runtime_error("empty relationship list");
  }

  for (const auto& item : relations) {
    auto relation{DecodeRelation(item, record, field, active)};
    if (!group) {
      field.relations.push_back(std::move(relation));
      continue;
    }

    if (relation.IsConditional()) {
      throw std::runtime_error("nested conditional comparison");
    }
    for (const auto& prior : group->relations) {
      if (relation.ConflictsWith(prior)) {
        throw std::runtime_error("duplicate guarded comparison");
      }
    }
    group->relations.push_back(std::move(relation));
  }
}

void DecodeComparison(
    const Json& node, const Type& record, const Property& field,
    PropertyCondition& condition) {
  condition.property = Text(node.at(keys::kProperty));
  const auto* sibling{record.FindProperty(condition.property)};
  if (!sibling || sibling == &field) {
    throw std::runtime_error("expected another property in condition");
  }

  const auto& type{*sibling->type.definition};
  if (!type.primitive && !type.enumeration) {
    throw std::runtime_error("condition requires a primitive or enum property");
  }

  const auto primitive{
      type.enumeration ? type.enumeration->underlying : *type.primitive};
  condition.value = DecodeLiteral(node.at(keys::kEquals), primitive);
  if (type.enumeration && !type.enumeration->FindValue(condition.value)) {
    throw std::runtime_error("invalid enum condition");
  }
}

PropertyCondition DecodeCondition(
    const Json& node, const Type& record, const Property& field,
    std::size_t depth = 0) {
  // Each pair of parentheses can introduce one OR group and one AND group.
  constexpr auto kMaxLevels{2 * (kMaxConditionDepth + 1)};
  if (depth > kMaxLevels || !node.is_object()) {
    throw std::runtime_error("invalid or excessively nested condition");
  }

  PropertyCondition condition{};
  if (node.contains(keys::kNegated)) {
    condition.negated = node.at(keys::kNegated).get<bool>();
  }

  const auto fields{node.size() - node.count(keys::kNegated)};
  if (node.contains(keys::kProperty) && fields == 2) {
    DecodeComparison(node, record, field, condition);
    return condition;
  }

  if (fields != 1 ||
      (!node.contains(keys::kAll) && !node.contains(keys::kAny))) {
    throw std::runtime_error("expected a comparison, all or any");
  }

  const bool all{node.contains(keys::kAll)};
  condition.kind = all ? ConditionKind::All : ConditionKind::Any;
  const auto& operands{Array(node, all ? keys::kAll : keys::kAny)};
  if (operands.size() < 2) throw std::runtime_error("incomplete condition");
  condition.operands.reserve(operands.size());
  for (const auto& operand : operands) {
    condition.operands.push_back(
        DecodeCondition(operand, record, field, depth + 1));
  }
  return condition;
}

void DecodeGuardedConstraints(
    const Json& rules, const Type& record, Property& field,
    ConditionalRules& group) {
  if (rules.contains(keys::kWhen)) {
    throw std::runtime_error("nested guarded rules");
  }

  const auto& type{*field.type.definition};
  group.constraints = DecodeConstraints(rules, type);
  const auto* scalar{
      type.components  ? &type.components->type
      : type.primitive ? &*type.primitive
                       : nullptr};
  if (!ConstraintsOverlap(field.type.constraints, group.constraints, scalar)) {
    throw std::runtime_error(
        "guarded constraint conflicts with property constraints");
  }

  const auto lookup{[&](const std::string& name) {
    return std::get_if<PrimitiveValue>(
        &record.FindProperty(name)->default_value);
  }};
  const bool active{group.condition.Evaluate(lookup).value_or(false)};
  if (active) {
    if (const auto* literal{
            std::get_if<PrimitiveValue>(&field.default_value)}) {
      CheckNumeric(group.constraints, *literal);
    }
  }

  DecodeComparisons(rules, record, field, &group, active);
  if (const auto* length{std::get_if<LengthConstraints>(&group.constraints)}) {
    if (length->max_length_bytes) {
      field.measurement = GuardMeasurement::LengthAndBytes;
    } else if (field.measurement == GuardMeasurement::None) {
      field.measurement = GuardMeasurement::Length;
    }
  }
}

void DecodeGuard(const Json& item, const Type& record, Property& field) {
  const bool required{item.contains(keys::kRequired)};
  const bool constrained{item.contains(keys::kConstraints)};
  if ((!required && !constrained) ||
      item.size() != 1u + required + constrained) {
    throw std::runtime_error("invalid guarded rules");
  }

  ConditionalRules group{};
  group.condition = DecodeCondition(item.at(keys::kCondition), record, field);
  if (std::ranges::find(
          field.conditional, group.condition, &ConditionalRules::condition) !=
      field.conditional.end()) {
    throw std::runtime_error("duplicate condition");
  }

  if (required) {
    if (field.authoring.is_required ||
        DecodeRule(item.at(keys::kRequired), group.required.emplace()) !=
            true) {
      throw std::runtime_error("invalid guarded required rule");
    }
  }

  if (constrained) {
    DecodeGuardedConstraints(item.at(keys::kConstraints), record, field, group);
  }

  field.conditional.push_back(std::move(group));
}
}  // namespace

void DecodeRelationships(
    const Json& rules, const Type& record, Property& field) {
  DecodeComparisons(rules, record, field);
  if (!rules.contains(keys::kWhen)) return;

  const auto& groups{Array(rules, keys::kWhen)};
  if (groups.empty()) throw std::runtime_error("empty guarded rule list");
  for (const auto& item : groups) DecodeGuard(item, record, field);
}

void CheckNumeric(const TypeConstraints& rules, const PrimitiveValue& value) {
  if (std::holds_alternative<std::monostate>(rules)) return;

  std::visit(
      [&](const auto& bounds) {
        if constexpr (requires { CheckBounds(bounds, value); }) {
          CheckBounds(bounds, value);
        }
      },
      rules);
}
}  // namespace detail
}  // namespace schema
}  // namespace prism
