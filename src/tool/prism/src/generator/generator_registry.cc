// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/generator/generator_registry.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "cpp/cpp_handlers.h"
#include "prism/concatenate.h"
#include "prism/generator/cpp/cpp_generator.h"
#include "prism/generator/schema_generator.h"

namespace prism {
namespace {
std::unique_ptr<Generator> CreateCppGenerator(
    std::span<const std::string> content, std::string& error) {
  auto bindings{CppBindings::Standard()};

  if (!content.empty() &&
      !CppBindings::Parse(content.front(), bindings, &error)) {
    error.insert(0, "invalid C++ bindings file 1: ");
    return nullptr;
  }

  for (std::size_t i{1}; i < content.size(); ++i) {
    if (!CppBindings::Extend(content[i], bindings, &error)) {
      error.insert(
          0, Concatenate(
                 "invalid C++ binding extension: file ", std::to_string(i + 1),
                 ": "));
      return nullptr;
    }
  }

  return std::make_unique<CppGenerator>(std::move(bindings));
}

std::unique_ptr<Generator> CreateSchemaGenerator(
    std::span<const std::string> content, std::string& error) {
  if (!content.empty()) {
    error = Concatenate(
        generator_name::kSchema, " generator does not accept bindings");
    return nullptr;
  }

  return std::make_unique<SchemaGenerator>();
}
}  // namespace

bool GeneratorRegistry::Register(std::string name, Factory factory) {
  if (name.empty() || !factory) return false;
  return factories_.emplace(std::move(name), factory).second;
}

bool GeneratorRegistry::Contains(std::string_view name) const {
  return factories_.contains(name);
}

std::unique_ptr<Generator> GeneratorRegistry::Create(
    std::string_view name, std::span<const std::string> bindings,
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
  registry.Register(generator_name::kCpp, CreateCppGenerator);
  registry.Register(
      generator_name::kCppHandlers, cpp_detail::CreateHandlerGenerator);
  registry.Register(generator_name::kSchema, CreateSchemaGenerator);
  return registry;
}
}  // namespace prism
