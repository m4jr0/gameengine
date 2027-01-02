// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_FRONTEND_SPELLING_H_
#define PRISM_FRONTEND_SPELLING_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
namespace spelling {
// Boolean literals are reserved tokens in every context.
inline constexpr std::string_view kTrue{"true"};
inline constexpr std::string_view kFalse{"false"};

[[nodiscard]] constexpr bool IsBooleanLiteral(std::string_view text) {
  return text == kTrue || text == kFalse;
}

[[nodiscard]] constexpr bool HasHexPrefix(std::string_view magnitude) {
  return magnitude.starts_with("0x") || magnitude.starts_with("0X");
}

// These names have special meaning only in specific grammar positions.
// They remain legal identifiers elsewhere.
inline constexpr std::string_view kAlias{"alias"};
inline constexpr std::string_view kComponents{"components"};
inline constexpr std::string_view kConst{"const"};
inline constexpr std::string_view kConstructor{"constructor"};
inline constexpr std::string_view kMessage{"message"};
inline constexpr std::string_view kFlags{"flags"};
inline constexpr std::string_view kMeta{"meta"};
inline constexpr std::string_view kRequired{"required"};
inline constexpr std::string_view kReserved{"reserved"};
inline constexpr std::string_view kSized{"sized"};
inline constexpr std::string_view kType{"type"};
inline constexpr std::string_view kWhen{"when"};

// Local type constraints. Relationship names live with their rules in
// kRelationKinds so the compiler and schema reader share the same spellings.
inline constexpr std::string_view kFinite{"finite"};
inline constexpr std::string_view kEqual{"equal"};
inline constexpr std::string_view kNotEqual{"not_equal"};
inline constexpr std::string_view kZero{"zero"};
inline constexpr std::string_view kNonzero{"nonzero"};
inline constexpr std::string_view kPositive{"positive"};
inline constexpr std::string_view kNegative{"negative"};
inline constexpr std::string_view kMin{"min"};
inline constexpr std::string_view kMax{"max"};
inline constexpr std::string_view kExclusiveMin{"exclusive_min"};
inline constexpr std::string_view kExclusiveMax{"exclusive_max"};
inline constexpr std::string_view kRange{"range"};
inline constexpr std::string_view kNonempty{"nonempty"};
inline constexpr std::string_view kMaxLength{"max_length"};
inline constexpr std::string_view kMaxLengthBytes{"max_length_bytes"};

[[nodiscard]] constexpr bool IsEqualityConstraint(std::string_view name) {
  return name == kEqual ||
         name == kNotEqual ||
         name == kZero ||
         name == kNonzero;
}

[[nodiscard]] constexpr bool IsSignConstraint(std::string_view name) {
  return name == kPositive || name == kNegative;
}

[[nodiscard]] constexpr bool TakesLowerBound(std::string_view name) {
  return name == kMin || name == kExclusiveMin || name == kRange;
}

[[nodiscard]] constexpr bool TakesUpperBound(std::string_view name) {
  return name == kMax || name == kExclusiveMax || name == kRange;
}
}  // namespace spelling
}  // namespace prism

#endif  // PRISM_FRONTEND_SPELLING_H_
