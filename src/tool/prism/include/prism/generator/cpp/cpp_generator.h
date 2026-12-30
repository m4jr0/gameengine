// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_GENERATOR_H_
#define PRISM_GENERATOR_CPP_CPP_GENERATOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include <iosfwd>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/cpp/cpp_bindings.h"
#include "prism/generator/generator.h"

namespace prism {
class CppHeaderGenerator : public Generator {
 public:
  [[nodiscard]] bool OwnsOutput(std::string_view content) const final;
};

class CppGenerator final : public CppHeaderGenerator {
 public:
  explicit CppGenerator(CppBindings bindings = CppBindings::Standard());

  bool Generate(
      const SemanticModel& model, std::string_view header_path,
      std::ostream& output, std::string& error) const override;

 private:
  CppBindings bindings_{};
};
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_GENERATOR_H_
