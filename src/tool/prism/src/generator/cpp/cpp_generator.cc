// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/generator/cpp/cpp_generator.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <ostream>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_model_validation.h"
#include "cpp_validators.h"
#include "cpp_writer.h"

namespace prism {
namespace {
using namespace cpp_detail;
bool CheckOutput(std::ostream& output, std::string& error) {
  if (output) return true;
  error = "cannot write generated C++ code";
  return false;
}
}  // namespace

CppGenerator::CppGenerator(CppBindings bindings)
    : bindings_{std::move(bindings)} {}

bool CppGenerator::Generate(
    const SemanticModel& model, std::string_view header_path,
    std::ostream& output, std::string& error) const {
  error.clear();

  if (!CheckPropertyOnlyConstraints(model, error)) return false;
  if (!ValidateModel(model, bindings_, error)) return false;

  const auto guard{GenerateIncludeGuard(header_path)};
  WriteHeader(guard, bindings_, output);
  WriteValidationIncludes(model, bindings_, output);
  WriteDependencyIncludes(model, bindings_, output);
  WriteNamespaceOpening(model.namespace_segments, output);
  WriteStructures(model, bindings_, output);
  WriteValidators(model, bindings_, output);
  WriteNamespaceClosing(model.namespace_segments, output);
  if (bindings_.comet_reflection) WriteReflection(model, output);
  WriteFooter(guard, output);

  return CheckOutput(output, error);
}
}  // namespace prism
