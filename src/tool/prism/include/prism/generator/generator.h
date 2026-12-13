// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_GENERATOR_H_
#define PRISM_GENERATOR_GENERATOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include <iosfwd>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/model.h"

namespace prism {
class Generator {
 public:
  virtual ~Generator() = default;

  virtual bool Generate(const SemanticModel& model,
                        std::string_view header_path, std::ostream& output,
                        std::string& error) const = 0;
};
}  // namespace prism

#endif  // PRISM_GENERATOR_GENERATOR_H_
