// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_GENERATOR_H_
#define PRISM_GENERATOR_CPP_CPP_GENERATOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include <map>
#include <string>
#include <string_view>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/generator.h"

namespace prism {
struct CppNativeBinding {
  std::string type{};
  std::string include{};
  std::string length_method{"size"};
  bool sequence{false};
};

struct CppBindings {
  std::map<PrimitiveType, std::string> types{};
  std::vector<std::string> includes{};
  std::map<std::string, CppNativeBinding> native_types{};
  std::map<std::string, CppNativeBinding> native_constants{};

  bool comet_reflection{false};

  static CppBindings Standard();
  static bool Extend(std::string_view content, CppBindings& bindings,
                     std::string* error = nullptr);
  static bool Parse(std::string_view content, CppBindings& bindings,
                    std::string* error = nullptr);
};

class CppGenerator final : public Generator {
 public:
  explicit CppGenerator(CppBindings bindings = CppBindings::Standard());

  bool Generate(const SemanticModel& model, std::string_view header_path,
                std::ostream& output, std::string& error) const override;

 private:
  CppBindings bindings_{};
};
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_GENERATOR_H_
