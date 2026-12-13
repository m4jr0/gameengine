// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "module_resolver.h"

#include <cstdio>
#include <utility>

#include "file_io.h"
#include "prism/frontend/lexer.h"
#include "prism/frontend/parser.h"
namespace prism {
namespace {
std::string QualifiedName(const std::vector<std::string_view>& segments) {
  std::size_t size{segments.empty() ? 0 : segments.size() - 1};
  for (const auto segment : segments) size += segment.size();

  std::string name{};
  name.reserve(size);

  for (const auto segment : segments) {
    if (!name.empty()) name += '.';
    name += segment;
  }

  return name;
}
}  // namespace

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
  using DirectoryIterator = std::filesystem::recursive_directory_iterator;
  const DirectoryIterator end{};

  for (DirectoryIterator it{root, error}; !error && it != end;
       it.increment(error)) {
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

bool ModuleResolver::IndexModule(const std::filesystem::path& path,
                                 std::string header) {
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

  const auto register_declarations{
      [&](const auto& declarations, bool is_external) {
        for (const auto& declaration : declarations) {
          segments.back() = declaration.name;
          declarations_[QualifiedName(segments)].push_back({
              .path = path,
              .is_external = is_external,
          });
        }
      }};

  register_declarations(unit.structures, false);
  register_declarations(unit.external_types, true);
  register_declarations(unit.external_constants, true);

  modules_.emplace(path, std::move(module));
  return true;
}

CompileResult ModuleResolver::Compile(const std::filesystem::path& path,
                                      std::string_view source) {
  active_.insert(path);

  auto result{
      prism::Compile(source, [this](const auto& segments, auto& imported) {
        return Resolve(segments, imported);
      })};

  active_.erase(path);
  return result;
}

bool ModuleResolver::ValidateOutputPath(
    const std::filesystem::path& output) const {
  if (output.empty()) return true;

  for (const auto& entry : modules_) {
    if (IsSameFile(entry.first, output)) return false;
  }

  return true;
}

bool ModuleResolver::ValidateModule(const std::filesystem::path& path) {
  if (active_.contains(path)) {
    std::fputs("circular import\n", stderr);
    return false;
  }

  if (validated_.contains(path)) return true;

  auto result{Compile(path, modules_.at(path).source)};
  if (!result.Succeeded()) {
    PrintDiagnostics(path.string().c_str(), result);
    return false;
  }

  validated_.emplace(path, std::move(result.model));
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

  const auto find_declaration{[&](const auto& declarations) {
    for (const auto& candidate : declarations) {
      if (candidate.name == segments.back()) {
        imported = candidate;
        return true;
      }
    }

    return false;
  }};

  if (find_declaration(model.external_constants) ||
      find_declaration(model.external_types)) {
    return true;
  }

  DeclaredType type{
      .name = std::string{segments.back()},
      .namespace_segments = {segments.begin(), segments.end() - 1},
      .is_external = declaration.is_external,
  };

  if (!type.is_external) {
    type.header_path = modules_.at(declaration.path).header;
  }

  imported = std::move(type);
  return true;
}
}  // namespace prism
