// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <cstdio>
#include <utility>
#include "file_io.h"
#include "module_resolver.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
namespace prism {
namespace {
std::string QualifiedName(const std::vector<std::string_view>& segments) {
  std::string name{};
  for (const auto segment : segments) {
    if (!name.empty()) name += '.';
    name += segment;
  }
  return name;
}
}
bool ModuleResolver::Index(const std::vector<std::filesystem::path>& roots) {
  modules_.clear();
  declarations_.clear();
  active_.clear();
  validated_.clear();
  for (const auto& root : roots) {
    if (!IndexRoot(root)) return false;
  }
  return true;
}

bool ModuleResolver::IndexRoot(const std::filesystem::path& root) {
  std::error_code error{};
  const std::filesystem::recursive_directory_iterator end{};
  for (std::filesystem::recursive_directory_iterator it{root, error};
       !error && it != end; it.increment(error)) {
    if (it->path().extension() != ".prism" || !it->is_regular_file(error)) {
      continue;
    }
    const auto path{std::filesystem::canonical(it->path(), error)};
    if (error) return false;
    auto header{it->path().lexically_relative(root)};
    header.replace_extension(".generated.h");
    if (!IndexModule(path, header.generic_string())) return false;
  }
  return !error;
}

bool ModuleResolver::IndexModule(const std::filesystem::path& path, std::string header) {
  if (const auto it{modules_.find(path)}; it != modules_.end()) {
    return it->second.header == header;
  }
  Module module{.header = std::move(header)};
  if (!ReadSource(path.string().c_str(), module.source)) return false;
  Lexer lexer{module.source};
  Parser parser{lexer};
  CompilationUnit unit{};
  CompileResult result{};
  if (!parser.ParseCompilationUnit(unit, result.diagnostics)) {
    PrintDiagnostics(path.string().c_str(), result);
    return false;
  }
  auto segments{unit.namespace_segments};
  segments.emplace_back();
  for (const auto& structure : unit.structures) {
    segments.back() = structure.name;
    declarations_[QualifiedName(segments)].push_back({path, false});
  }
  for (const auto& type : unit.external_types) {
    segments.back() = type.name;
    declarations_[QualifiedName(segments)].push_back({path, true});
  }
  for (const auto& constant : unit.external_constants) {
    segments.back() = constant.name;
    declarations_[QualifiedName(segments)].push_back({path, true});
  }
  modules_.emplace(path, std::move(module));
  return true;
}

CompileResult ModuleResolver::Compile(const std::filesystem::path& path,
                                      std::string_view source) {
  active_.insert(path);
  auto result{Compiler{}.Compile(source, [this](const auto& segments, auto& imported) {
    return Resolve(segments, imported);
  })};
  active_.erase(path);
  return result;
}

bool ModuleResolver::ValidateOutputPath(const std::filesystem::path& output) const {
  if (output.empty()) return true;
  for (const auto& entry : modules_) {
    if (IsSameFile(entry.first, output)) return false;
  }
  return true;
}

bool ModuleResolver::ValidateModule(const std::filesystem::path& path) {
  if (active_.contains(path)) {
    std::fputs("Circular import\n", stderr);
    return false;
  }
  if (validated_.contains(path)) return true;
  const auto result{Compile(path, modules_.at(path).source)};
  if (!result.Succeeded()) {
    PrintDiagnostics(path.string().c_str(), result);
    return false;
  }
  validated_.emplace(path, result.model);
  return true;
}

bool ModuleResolver::Resolve(const std::vector<std::string_view>& segments,
                             Symbol& imported) {
  if (segments.empty()) return false;
  const auto it{declarations_.find(QualifiedName(segments))};
  if (it == declarations_.end() || it->second.size() != 1) return false;
  const auto& declaration{it->second.front()};
  if (!ValidateModule(declaration.path)) return false;
  const auto& model{validated_.at(declaration.path)};
  for (const auto& constant : model.external_constants) {
    if (constant.name == segments.back()) {
      imported = constant;
      return true;
    }
  }
  for (const auto& external : model.external_types) {
    if (external.name == segments.back()) {
      imported = external;
      return true;
    }
  }
  DeclaredType type{};
  type.name = segments.back();
  type.namespace_segments.assign(segments.begin(), segments.end() - 1);
  type.is_external = declaration.is_external;
  if (!type.is_external) {
    type.header_path = modules_.at(declaration.path).header;
  }
  imported = std::move(type);
  return true;
}
}
