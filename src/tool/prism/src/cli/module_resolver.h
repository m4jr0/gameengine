// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#pragma once
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "prism/compiler.h"
#include "prism/frontend/ast.h"
namespace prism {
class ModuleResolver {
 public:
  ModuleResolver() = default;
  ModuleResolver(const ModuleResolver&) = delete;
  ModuleResolver& operator=(const ModuleResolver&) = delete;
  ModuleResolver(ModuleResolver&&) = delete;
  ModuleResolver& operator=(ModuleResolver&&) = delete;

  bool Index(const std::vector<std::filesystem::path>& roots,
             std::size_t jobs = 1);

  CompileResult Compile(const std::filesystem::path& path,
                        std::string_view source);

  [[nodiscard]] bool ValidateOutputPath(
      const std::filesystem::path& output) const;

 private:
  struct Declaration {
    const std::filesystem::path* path{};
    bool is_external{false};
    bool is_ambiguous{false};
  };

  struct Module {
    std::string header{};
    std::string source{};
    CompilationUnit unit{};
  };

  bool IndexRoot(const std::filesystem::path& root);
  bool IndexModule(const std::filesystem::path& path, std::string header);

  bool Resolve(const std::vector<std::string_view>& segments, Symbol& imported);

  bool ValidateModule(const std::filesystem::path& path);

  std::map<std::filesystem::path, Module> modules_{};
  std::unordered_map<std::string, Declaration> declarations_{};
  std::set<std::filesystem::path> active_{};
  std::map<std::filesystem::path, SemanticModel> validated_{};
};
}  // namespace prism
