// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_NAMES_H_
#define PRISM_GENERATOR_CPP_CPP_NAMES_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/symbol.h"

namespace prism {
namespace cpp_detail {
[[nodiscard]] std::string GenerateFlagBitsName(std::string_view name);
[[nodiscard]] std::string GenerateQualifiedFlagBitsName(
    const DeclaredType& type);

bool IsCppIdentifier(std::string_view name);

std::string QualifiedName(const DeclaredType& type);
std::string QualifiedName(const DeclaredConstant& constant);
}  // namespace cpp_detail
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_NAMES_H_
