// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_GENERATOR_H_
#define PRISM_GENERATOR_CPP_CPP_GENERATOR_H_

#include "prism/generator/generator.h"

namespace prism {
class CppGenerator final : public Generator {
 public:
  bool Generate(const SemanticModel& model, std::string_view header_path,
                std::ostream& output,
                std::string& error) const override;
};
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_GENERATOR_H_
