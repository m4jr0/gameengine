// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_WRITER_H_
#define PRISM_GENERATOR_CPP_CPP_WRITER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/cpp/cpp_bindings.h"
#include "prism/semantic/model.h"

namespace prism {
namespace cpp_detail {
std::string GenerateIncludeGuard(std::string_view path);

void WriteString(std::ostream& out, std::string_view text);
void WriteHeader(
    std::string_view guard, const CppBindings& bindings, std::ostream& output);
void WriteDependencyIncludes(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output);
void WriteNamespaceOpening(
    std::span<const std::string> segments, std::ostream& output);
void WriteNamespaceClosing(
    std::span<const std::string> segments, std::ostream& output);
void WriteStructures(
    const SemanticModel& model, const CppBindings& bindings,
    std::ostream& output);
void WriteDefault(
    const DefaultValue& value, const CppBindings& bindings,
    std::ostream& output);
void WriteReflection(const SemanticModel& model, std::ostream& output);
void WriteFooter(std::string_view guard, std::ostream& output);
}  // namespace cpp_detail
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_WRITER_H_
