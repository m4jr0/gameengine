// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_VALIDATORS_H_
#define PRISM_GENERATOR_CPP_CPP_VALIDATORS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <iosfwd>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/cpp/cpp_bindings.h"
#include "prism/semantic/model.h"

namespace prism {
namespace cpp_detail {
// Emit validation code for the generated records.
void WriteValidationIncludes(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output);
void WriteValidators(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output);
}  // namespace cpp_detail
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_VALIDATORS_H_
