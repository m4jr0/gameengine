// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_SYMBOL_H_
#define PRISM_SEMANTIC_SYMBOL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/type.h"

namespace prism {
using PrimitiveValue =
    std::variant<bool, std::int64_t, std::uint64_t, float, double>;

struct TypeArgument;

struct GenericParameter {
  std::string name{};
  std::optional<PrimitiveType> value_type{};
};

// Named scalar members in authored order. Native storage order is independent.
struct Components {
  PrimitiveType type{};
  std::vector<std::string> names{};
};

struct EnumMember {
  std::string name{};
  std::string alias{};
  PrimitiveValue value{};
  bool is_reserved{false};

  [[nodiscard]] const std::string& GetAuthoredName() const noexcept {
    return alias.empty() ? name : alias;
  }
};

struct Enumeration {
  PrimitiveType underlying{};
  std::vector<EnumMember> members{};

  // Reserve declared names as well as aliases. Only one spelling is accepted
  // on input, and every wire value has exactly one owner.
  [[nodiscard]] bool CanAdd(const EnumMember& candidate) const {
    if (candidate.name == candidate.alias ||
        (candidate.is_reserved && !candidate.alias.empty()))
      return false;
    for (const auto& member : members) {
      if (member.value == candidate.value ||
          member.name == candidate.name ||
          member.alias == candidate.name ||
          member.name == candidate.alias ||
          (!candidate.alias.empty() && member.alias == candidate.alias))
        return false;
    }
    return true;
  }

  [[nodiscard]] const EnumMember* FindMember(std::string_view name) const {
    for (const auto& member : members)
      if (!member.is_reserved && member.name == name) return &member;
    return nullptr;
  }

  [[nodiscard]] const EnumMember* FindValue(const PrimitiveValue& value) const {
    for (const auto& member : members)
      if (!member.is_reserved && member.value == value) return &member;
    return nullptr;
  }

  [[nodiscard]] const EnumMember* DefaultMember() const {
    for (const auto& member : members)
      if (!member.is_reserved) return &member;
    return nullptr;
  }
};

struct DeclaredType {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  std::string header_path{};
  std::vector<std::vector<PrimitiveType>> constructors{};
  std::vector<GenericParameter> type_parameters{};
  std::vector<TypeArgument> type_arguments{};
  bool is_external{false};
  bool is_sized{false};
  std::optional<Components> components{};
  std::optional<Enumeration> enumeration{};
};

using Type = std::variant<PrimitiveType, DeclaredType>;

struct TypeArgument {
  Type type{};
  std::optional<std::variant<std::int64_t, std::uint64_t>> value{};
};

struct DeclaredConstant {
  std::string name{};
  std::vector<std::string> namespace_segments{};
  Type type{};
};

using Symbol = std::variant<DeclaredType, DeclaredConstant>;
}  // namespace prism

#endif  // PRISM_SEMANTIC_SYMBOL_H_
