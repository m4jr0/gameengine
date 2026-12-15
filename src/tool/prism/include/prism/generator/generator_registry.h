// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_GENERATOR_REGISTRY_H_
#define PRISM_GENERATOR_GENERATOR_REGISTRY_H_

// External. ///////////////////////////////////////////////////////////////////
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/generator.h"

namespace prism {
class GeneratorRegistry {
 public:
  using Factory = std::function<std::unique_ptr<Generator>(
      std::span<const std::string>, std::string&)>;

  bool Register(std::string name, Factory factory);

  [[nodiscard]] bool Contains(std::string_view name) const;

  [[nodiscard]] std::unique_ptr<Generator> Create(
      std::string_view name, std::span<const std::string> bindings,
      std::string& error) const;

  static GeneratorRegistry Builtins();

 private:
  std::map<std::string, Factory, std::less<>> factories_{};
};
}  // namespace prism

#endif  // PRISM_GENERATOR_GENERATOR_REGISTRY_H_
