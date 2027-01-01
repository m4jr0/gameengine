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

#include "prism/concatenate.h"
#include "prism/semantic/model.h"

namespace prism {
namespace generator_name {
inline constexpr char kCpp[]{"cpp"};
inline constexpr char kCppHandlers[]{"cpp-handlers"};
inline constexpr char kSchema[]{"schema"};
}  // namespace generator_name

class Generator {
 public:
  virtual ~Generator() = default;

  // Each backend must recognize its own output before the CLI can replace it.
  [[nodiscard]] virtual bool OwnsOutput(std::string_view content) const = 0;

  virtual bool Generate(
      const SemanticModel& model, std::string_view header_path,
      std::ostream& output, std::string& error) const = 0;

 protected:
  // Backends that emit only property-level rules must never silently drop
  // a constraint on an argument, even several containers deep.
  [[nodiscard]] static bool CheckPropertyOnlyConstraints(
      const SemanticModel& model, std::string& error) {
    for (const auto& record : model.structures) {
      for (const auto& field : record.properties) {
        if (field.type.HasConstrainedArguments()) {
          error = Concatenate(
              record.name, ".", field.name,
              ": generator does not support constraints on type arguments");
          return false;
        }
      }
    }

    return true;
  }
};
}  // namespace prism

#endif  // PRISM_GENERATOR_GENERATOR_H_
