// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_SYMBOL_H_
#define PRISM_SEMANTIC_SYMBOL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <bit>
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

struct Components {
  PrimitiveType type{};
  std::vector<std::string> names{};
};

struct EnumMember {
  std::string name{};
  std::string alias{};
  PrimitiveValue value{};
  bool is_reserved{false};

  [[nodiscard]] bool HasValidAlias() const {
    return alias.empty() || (!is_reserved && alias != name);
  }

  // Member names and authored aliases share a single spelling space.
  [[nodiscard]] bool ConflictsWith(const EnumMember& other) const {
    if (value == other.value || name == other.name) return true;

    if (!alias.empty() && (alias == other.name || alias == other.alias)) {
      return true;
    }

    return !other.alias.empty() && name == other.alias;
  }

  [[nodiscard]] const std::string& GetAuthoredName() const noexcept {
    return alias.empty() ? name : alias;
  }
};

struct Enumeration {
  PrimitiveType underlying{};
  std::vector<EnumMember> members{};
  bool is_flags{false};

  // Only individual bits grant permission. A named combination such as
  // ReadWrite = 0x3 requires Read = 0x1 and Write = 0x2 to exist.
  [[nodiscard]] std::uint64_t AllowedBits() const {
    std::uint64_t mask{0};
    for (const auto& member : members) {
      if (member.is_reserved) continue;
      const auto bits{std::get<std::uint64_t>(member.value)};
      if (std::has_single_bit(bits)) mask |= bits;
    }

    return mask;
  }

  // Check after all declarations so numeric masks can precede their bits.
  [[nodiscard]] bool HasValidCombinations() const {
    if (!is_flags) return true;

    const auto allowed{AllowedBits()};

    for (const auto& member : members) {
      if (member.is_reserved) continue;

      if ((std::get<std::uint64_t>(member.value) & ~allowed) != 0) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] bool AcceptsValue(const PrimitiveValue& value) const {
    if (!is_flags) return FindValue(value) != nullptr;

    const auto* bits{std::get_if<std::uint64_t>(&value)};
    if (!bits) return false;
    if (*bits == 0) return FindValue(value) != nullptr;

    return (*bits & ~AllowedBits()) == 0;
  }

  // TODO(m4jr0): consider hashing values and spellings separately if large
  // enums make these repeated linear scans a compilation bottleneck.
  [[nodiscard]] bool CanAdd(const EnumMember& candidate) const {
    if (is_flags) {
      const auto* bits{std::get_if<std::uint64_t>(&candidate.value)};
      if (!bits) return false;
      if (candidate.is_reserved && *bits != 0 && !std::has_single_bit(*bits)) {
        return false;
      }
    }

    if (!candidate.HasValidAlias()) return false;

    for (const auto& member : members) {
      if (member.ConflictsWith(candidate)) return false;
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
