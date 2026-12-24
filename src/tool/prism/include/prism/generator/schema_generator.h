// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_SCHEMA_GENERATOR_H_
#define PRISM_GENERATOR_SCHEMA_GENERATOR_H_

#include "prism/generator/generator.h"

namespace prism {
class SchemaGenerator final : public Generator {
 public:
  [[nodiscard]] bool OwnsOutput(std::string_view content) const override;
  bool Generate(const SemanticModel& model, std::string_view header_path,
                std::ostream& output, std::string& error) const override;
};
}  // namespace prism

#endif  // PRISM_GENERATOR_SCHEMA_GENERATOR_H_
