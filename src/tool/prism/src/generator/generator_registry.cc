// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "prism/generator/generator_registry.h"

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/cpp/cpp_generator.h"
namespace prism {
namespace {
std::unique_ptr<Generator> CreateCppGenerator(std::span<const std::string> content,
                                              std::string& error) {
  auto bindings{CppBindings::Standard()};
  if (!content.empty() && !CppBindings::Parse(content.front(), bindings, &error)) {
    error = "invalid C++ bindings file 1: " + error;
    return nullptr;
  }

  for (std::size_t i{1}; i < content.size(); ++i) {
    if (!CppBindings::Extend(content[i], bindings, &error)) {
      error = "invalid C++ binding extension: file " + std::to_string(i + 1) + ": " + error;
      return nullptr;
    }
  }

  return std::make_unique<CppGenerator>(std::move(bindings));
}
}  // namespace

bool GeneratorRegistry::Register(std::string name, Factory factory) {
  if (name.empty() || !factory) return false;
  return factories_.emplace(std::move(name), std::move(factory)).second;
}

bool GeneratorRegistry::Contains(std::string_view name) const {
  return factories_.contains(name);
}

std::unique_ptr<Generator> GeneratorRegistry::Create(std::string_view name,
                                                     std::span<const std::string> bindings,
                                                     std::string& error) const {
  const auto it{factories_.find(name)};
  if (it == factories_.end()) {
    error = "unknown generator";
    return nullptr;
  }

  return it->second(bindings, error);
}

GeneratorRegistry GeneratorRegistry::Builtins() {
  GeneratorRegistry registry{};
  registry.Register("cpp", CreateCppGenerator);
  return registry;
}
}  // namespace prism
