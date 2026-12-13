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
std::unique_ptr<Generator> CreateCppGenerator(std::string_view content,
                                              std::string& error) {
  auto bindings{CppBindings::Standard()};
  if (!content.empty() && !CppBindings::Parse(content, bindings)) {
    error = "invalid C++ bindings file";
    return nullptr;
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
                                                     std::string_view bindings,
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
