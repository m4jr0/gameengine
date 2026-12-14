// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "module_resolver.h"

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <thread>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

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

bool IsPrismFile(const std::filesystem::directory_entry& entry,
                 std::error_code& error) {
  return entry.path().extension() == ".prism" && entry.is_regular_file(error);
}

std::filesystem::path ResolveFilePath(
    const std::filesystem::directory_entry& entry, std::error_code& error) {
  if (entry.is_symlink(error)) {
    return std::filesystem::canonical(entry.path(), error);
  }

  return entry.path();
}
}  // namespace

bool ModuleResolver::Index(const std::vector<std::filesystem::path>& roots,
                           std::size_t jobs, bool public_headers) {
  declarations_.clear();
  modules_.clear();
  active_.clear();
  validated_.clear();

  for (const auto& root : roots) {
    if (!IndexRoot(root, public_headers)) return false;
  }

  std::vector<IndexedModule> indexed{};
  indexed.reserve(modules_.size());
  for (auto& [path, module] : modules_) {
    indexed.push_back({.path = &path, .module = &module});
  }

  ParseModules(indexed, jobs);
  return ConsolidateDeclarations(indexed);
}

void ModuleResolver::ParseModule(IndexedModule& entry) {
  auto& source{entry.module->source};
  if (!ReadSource(entry.path->string().c_str(), source)) return;

  Lexer lexer{source};
  Parser parser{lexer};
  DeclarationIndex index{};
  if (!parser.ParseDeclarationIndex(index, entry.result.diagnostics)) return;

  auto segments{std::move(index.namespace_segments)};
  // Reuse the final segment for each declaration name.
  segments.emplace_back();
  entry.declarations.reserve(index.declarations.size());

  for (const auto& declaration : index.declarations) {
    segments.back() = declaration.name;
    entry.declarations.emplace_back(QualifiedName(segments),
                                    declaration.is_external);
  }

  entry.succeeded = true;
}

void ModuleResolver::ParseModules(std::vector<IndexedModule>& indexed,
                                  std::size_t jobs) {
  const auto worker_count{std::min(jobs, indexed.size())};

  if (worker_count <= 1) {
    for (auto& entry : indexed) {
      ParseModule(entry);
    }
  } else {
    std::atomic_size_t next{};

    const auto worker{[&] {
      for (;;) {
        const auto i{next.fetch_add(1, std::memory_order_relaxed)};
        if (i >= indexed.size()) return;
        ParseModule(indexed[i]);
      }
    }};

    std::vector<std::jthread> workers{};
    // Subtract current thread.
    workers.reserve(worker_count - 1);

    for (std::size_t i{1}; i < worker_count; ++i) {
      workers.emplace_back(worker);
    }

    worker();
  }
}

bool ModuleResolver::ConsolidateDeclarations(
    std::vector<IndexedModule>& indexed) {
  // Reserve space for the declaration index before consolidating results.
  std::size_t declaration_count{};
  for (const auto& entry : indexed) {
    declaration_count += entry.declarations.size();
  }

  declarations_.reserve(declaration_count);

  // Register declarations in canonical path order after joining workers.
  for (auto& entry : indexed) {
    if (!entry.succeeded) {
      PrintDiagnostics(entry.path->string().c_str(), entry.result);
      return false;
    }

    for (auto& [name, is_external] : entry.declarations) {
      const auto [it, inserted]{declarations_.try_emplace(
          std::move(name),
          Declaration{.path = entry.path, .is_external = is_external})};

      if (!inserted && !it->second.conflicting_path) {
        it->second.conflicting_path = entry.path;
      }
    }
  }

  return true;
}

bool ModuleResolver::IndexRoot(const std::filesystem::path& root,
                               bool public_headers) {
  std::error_code error{};
  const auto canonical_root{std::filesystem::canonical(root, error)};
  if (error) return false;

  using DirectoryIterator = std::filesystem::recursive_directory_iterator;
  const DirectoryIterator end{};

  for (DirectoryIterator it{canonical_root, error}; !error && it != end;
       it.increment(error)) {
    const auto is_prism{IsPrismFile(*it, error)};
    if (error) return false;
    if (!is_prism) continue;

    const auto path{ResolveFilePath(*it, error)};
    if (error) return false;

    auto header{it->path().lexically_relative(canonical_root)};
    header.replace_extension(public_headers ? ".h" : ".generated.h");

    if (!IndexModule(path, header.generic_string())) return false;
  }

  return !error;
}

bool ModuleResolver::IndexModule(const std::filesystem::path& path,
                                 std::string header) {
  if (const auto it{modules_.find(path)}; it != modules_.end()) {
    return it->second.header == header;
  }

  modules_.emplace(path, Module{.header = std::move(header)});
  return true;
}

CompileResult ModuleResolver::Compile(const std::filesystem::path& path,
                                      std::string_view source) {
  active_.insert(path);

  const auto resolve{[this](const auto& segments, auto& imported) {
    return Resolve(segments, imported);
  }};

  auto result{prism::Compile(source, resolve)};

  active_.erase(path);
  return result;
}

bool ModuleResolver::ValidateOutputPath(
    const std::filesystem::path& output) const {
  if (output.empty()) return true;

  std::error_code error{};
  const auto status{std::filesystem::status(output, error)};

  // A missing destination cannot alias an existing indexed source.
  if (status.type() == std::filesystem::file_type::not_found &&
      (!error || error == std::errc::no_such_file_or_directory)) {
    return true;
  }

  if (error) return false;

  const auto path{std::filesystem::canonical(output, error)};
  if (error) return false;
  if (modules_.contains(path)) return false;

  // Preserve hard-link protection for existing destinations.
  for (const auto& entry : modules_) {
    if (IsSameFile(entry.first, path)) return false;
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

  const auto name{QualifiedName(segments)};
  const auto it{declarations_.find(name)};
  if (it == declarations_.end()) {
    std::fprintf(stderr, "unresolved import '%s'\n", name.c_str());
    return false;
  }

  if (it->second.conflicting_path) {
    std::fprintf(stderr, "ambiguous import '%s': %s and %s\n", name.c_str(),
                 it->second.path->string().c_str(),
                 it->second.conflicting_path->string().c_str());
    return false;
  }

  const auto& declaration{it->second};
  const auto& path{*declaration.path};
  if (!ValidateModule(path)) return false;

  const auto& model{validated_.at(path)};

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
    type.header_path = modules_.at(path).header;
  }

  imported = std::move(type);
  return true;
}
}  // namespace prism
