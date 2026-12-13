// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#pragma once
// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "prism/compiler.h"
namespace prism {
class ModuleResolver {
 public:
  ModuleResolver() = default;
  ModuleResolver(const ModuleResolver&) = delete;
  ModuleResolver& operator=(const ModuleResolver&) = delete;
  ModuleResolver(ModuleResolver&&) = delete;
  ModuleResolver& operator=(ModuleResolver&&) = delete;

  bool Index(const std::vector<std::filesystem::path>& roots,
             std::size_t jobs = 1, bool public_headers = false);

  CompileResult Compile(const std::filesystem::path& path,
                        std::string_view source);

  [[nodiscard]] bool ValidateOutputPath(
      const std::filesystem::path& output) const;

 private:
  struct Declaration {
    const std::filesystem::path* path{};
    const std::filesystem::path* conflicting_path{};
    bool is_external{false};
  };

  struct Module {
    std::string header{};
    std::string source{};
  };

  struct IndexedModule {
    const std::filesystem::path* path{};
    Module* module{};
    std::vector<std::pair<std::string, bool>> declarations{};
    CompileResult result{};
    bool succeeded{false};
  };

  static void ParseModule(IndexedModule& entry);
  static void ParseModules(std::vector<IndexedModule>& indexed,
                           std::size_t jobs);

  bool ConsolidateDeclarations(std::vector<IndexedModule>& indexed);

  bool IndexRoot(const std::filesystem::path& root, bool public_headers);
  bool IndexModule(const std::filesystem::path& path, std::string header);

  bool Resolve(const std::vector<std::string_view>& segments, Symbol& imported);

  bool ValidateModule(const std::filesystem::path& path);

  std::map<std::filesystem::path, Module> modules_{};
  std::unordered_map<std::string, Declaration> declarations_{};
  std::set<std::filesystem::path> active_{};
  std::map<std::filesystem::path, SemanticModel> validated_{};
};
}  // namespace prism
