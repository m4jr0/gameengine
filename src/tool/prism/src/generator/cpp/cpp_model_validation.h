// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_MODEL_VALIDATION_H_
#define PRISM_GENERATOR_CPP_CPP_MODEL_VALIDATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/cpp/cpp_bindings.h"
#include "prism/semantic/model.h"

namespace prism {
namespace cpp_detail {
// Check that the semantic model can be represented by these C++ bindings.
bool ValidateModel(
    const SemanticModel& model, const CppBindings& bindings,
    std::string& error);
}  // namespace cpp_detail
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_MODEL_VALIDATION_H_
