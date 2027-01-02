// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SRC_SEMANTIC_CONDITION_INDEX_H_
#define PRISM_SRC_SEMANTIC_CONDITION_INDEX_H_

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/condition.h"

namespace prism {
// Temporary per-property lookup for the compiler and schema loader. Keep
// groups in declaration order, even when the vector grows or the hash collides.
class ConditionIndex {
 public:
  explicit ConditionIndex(std::vector<ConditionalRules>& groups)
      : groups_{groups} {}

  [[nodiscard]] std::pair<ConditionalRules&, bool> FindOrAdd(
      PropertyCondition condition) {
    // Most fields have only a handful of guards. Avoid allocating an index
    // for them, but avoid a quadratic scan for large sets of cases.
    constexpr std::size_t kLinearLimit{8};
    if (groups_.size() < kLinearLimit) {
      const auto found{
          std::ranges::find(groups_, condition, &ConditionalRules::condition)};
      if (found != groups_.end()) return {*found, false};
    } else {
      if (indices_.empty()) {
        for (std::size_t i{0}; i < groups_.size(); ++i) {
          indices_.emplace(Hash(groups_[i].condition), i);
        }
      }

      const auto hash{Hash(condition)};
      const auto [first, last]{indices_.equal_range(hash)};
      for (auto it{first}; it != last; ++it) {
        auto& group{groups_[it->second]};
        if (group.condition == condition) return {group, false};
      }
      indices_.emplace(hash, groups_.size());
    }

    auto& group{groups_.emplace_back()};
    group.condition = std::move(condition);
    return {group, true};
  }

 private:
  static std::size_t Hash(const PropertyCondition& condition) {
    std::size_t hash{static_cast<std::size_t>(condition.kind)};
    // Mix in operand order using the 32-bit golden ratio constant.
    constexpr std::size_t kGoldenRatio{0x9e3779b9u};
    const auto mix{[&](std::size_t part) {
      hash ^= part + kGoldenRatio + (hash << 6) + (hash >> 2);
    }};

    mix(condition.negated);
    if (condition.kind == ConditionKind::Comparison) {
      mix(std::hash<std::string>{}(condition.property));
      mix(std::hash<PrimitiveValue>{}(condition.value));
    } else {
      for (const auto& operand : condition.operands) mix(Hash(operand));
    }
    return hash;
  }

  std::vector<ConditionalRules>& groups_;
  std::unordered_multimap<std::size_t, std::size_t> indices_{};
};
}  // namespace prism

#endif  // PRISM_SRC_SEMANTIC_CONDITION_INDEX_H_
