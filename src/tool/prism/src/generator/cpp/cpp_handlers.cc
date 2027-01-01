// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_handlers.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <map>
#include <ostream>
#include <set>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_binding_utils.h"
#include "cpp_names.h"
#include "cpp_writer.h"
#include "prism/concatenate.h"
#include "prism/generator/cpp/cpp_generator.h"

namespace prism {
namespace cpp_detail {
namespace {
constexpr std::string_view kDocument{"document"};
constexpr std::string_view kCollection{"collection"};
constexpr std::string_view kNamespace{"namespace"};
constexpr std::string_view kAlias{"alias"};
constexpr std::string_view kTemplate{"template"};
constexpr std::string_view kInclude{"include"};
constexpr std::string_view kHandlers{"handlers"};
constexpr std::string_view kType{"type"};
constexpr std::string_view kFields{"fields"};
constexpr std::string_view kAfter{"after"};

struct Handler {
  std::string type{};
  std::vector<std::string> fields{};
  std::vector<std::string> after{};
};

struct Registry {
  std::string document{};
  std::string collection{};
  std::vector<std::string> namespace_segments{};
  std::string alias{};
  std::string group{};
  std::vector<std::string> headers{};
  std::vector<Handler> handlers{};
};

bool ParseQualifiedName(
    std::string_view name, std::string_view separator,
    std::vector<std::string>* segments = nullptr) {
  while (true) {
    const auto position{name.find(separator)};
    const auto segment{name.substr(0, position)};

    if (!IsCppIdentifier(segment)) return false;
    if (segments) segments->emplace_back(segment);
    if (position == std::string_view::npos) return true;

    name.remove_prefix(position + separator.size());
  }
}

bool IsAvailableName(
    std::string_view name, const std::vector<std::string>& names) {
  return IsCppIdentifier(name) && std::ranges::find(names, name) == names.end();
}

bool ReadNames(const toml::node* node, std::vector<std::string>& names) {
  const auto* array{node ? node->as_array() : nullptr};
  if (!array) return false;

  for (const auto& item : *array) {
    auto name{item.value<std::string>()};
    if (!name || !IsAvailableName(*name, names)) {
      return false;
    }

    names.push_back(std::move(*name));
  }

  return true;
}

bool ReadRegistrySettings(
    const toml::table& table, Registry& registry, std::string& error) {
  if (!ValidateKeys(
          table, {kDocument, kCollection, kNamespace, kAlias, kTemplate,
                  kInclude, kHandlers})) {
    error = "unknown handler registry key";
    return false;
  }

  registry.document = table[kDocument].value_or("");
  registry.collection = table[kCollection].value_or("");
  registry.alias = table[kAlias].value_or("");
  registry.group = table[kTemplate].value_or("");

  if (!ParseQualifiedName(registry.document, ".") ||
      !ParseQualifiedName(registry.collection, ".")) {
    error = "invalid handler document or collection name";
    return false;
  }

  const auto scope{table[kNamespace].value_or("")};
  if (!ParseQualifiedName(scope, "::", &registry.namespace_segments) ||
      !IsCppIdentifier(registry.alias) ||
      !IsCppIdentifier(registry.group)) {
    error = "invalid C++ registry namespace, alias or template";
    return false;
  }

  return true;
}

bool ReadHandler(const toml::node& node, Handler& handler, std::string& error) {
  const auto* entry{node.as_table()};
  if (!entry) {
    error = "expected a handler table";
    return false;
  }

  handler.type = (*entry)[kType].value_or("");
  if (!ValidateKeys(*entry, {kType, kFields, kAfter})) {
    error = Concatenate("invalid handler key for '", handler.type, "'");
    return false;
  }

  if (!IsCppIdentifier(handler.type)) {
    error = Concatenate("invalid handler type '", handler.type, "'");
    return false;
  }

  if (!ReadNames(entry->get(kFields), handler.fields) ||
      handler.fields.empty()) {
    error = Concatenate("invalid handler fields for '", handler.type, "'");
    return false;
  }

  const auto* dependencies{entry->get(kAfter)};
  if (dependencies && !ReadNames(dependencies, handler.after)) {
    error =
        Concatenate("invalid handler dependencies for '", handler.type, "'");
    return false;
  }

  return true;
}

bool ParseRegistry(
    const toml::table& table, Registry& registry, bool extension,
    std::string& error) {
  if (extension) {
    if (!ValidateKeys(table, {kInclude, kHandlers})) {
      error = "handler extensions only accept include and handlers";
      return false;
    }
  } else if (!ReadRegistrySettings(table, registry, error)) {
    return false;
  }

  auto header{table[kInclude].value<std::string>()};
  const auto* entries{table[kHandlers].as_array()};

  if (!header || !IsHeader(*header) || !entries || entries->empty()) {
    error = "expected an include and one or more [[handlers]] entries";
    return false;
  }

  registry.headers.push_back(std::move(*header));

  for (const auto& node : *entries) {
    Handler handler{};
    if (!ReadHandler(node, handler, error)) return false;

    registry.handlers.push_back(std::move(handler));
  }

  return true;
}

bool LoadRegistry(
    std::span<const std::string> content, Registry& registry,
    std::string& error) {
  if (content.empty()) {
    error =
        Concatenate(generator_name::kCppHandlers, " requires a binding file");
    return false;
  }

  for (std::size_t i{0}; i < content.size(); ++i) {
    try {
      // File zero names the Prism document and the C++ group to generate.
      // Later files can add an include and handlers to that same group.
      if (ParseRegistry(toml::parse(content[i]), registry, i != 0, error)) {
        continue;
      }
    } catch (const toml::parse_error& exception) {
      error = exception.what();
    }

    error.insert(
        0, Concatenate("handler bindings file ", std::to_string(i + 1), ": "));
    return false;
  }

  return true;
}

struct Dependencies {
  std::vector<std::size_t> dependents{};
  std::size_t remaining{0};
};

bool ResolveDependencies(
    const std::vector<Handler>& handlers, std::vector<Dependencies>& graph,
    std::string& error) {
  std::map<std::string_view, std::size_t> indices{};

  for (std::size_t i{0}; i < handlers.size(); ++i) {
    if (!indices.emplace(handlers[i].type, i).second) {
      error = Concatenate("duplicate handler: ", handlers[i].type);
      return false;
    }
  }

  graph.resize(handlers.size());
  for (std::size_t i{0}; i < handlers.size(); ++i) {
    for (const auto& dependency : handlers[i].after) {
      const auto it{indices.find(dependency)};
      if (it == indices.end()) {
        error = Concatenate(
            handlers[i].type, " depends on unknown handler ", dependency);
        return false;
      }

      graph[it->second].dependents.push_back(i);
      ++graph[i].remaining;
    }
  }

  return true;
}

bool OrderHandlers(Registry& registry, std::string& error) {
  auto& handlers{registry.handlers};
  std::vector<Dependencies> graph{};
  if (!ResolveDependencies(handlers, graph, error)) return false;

  // Only handlers with all dependencies resolved are ready.
  // When several are ready, choose the earliest declaration in the combined
  // file order.
  std::set<std::size_t> ready{};

  for (std::size_t i{0}; i < graph.size(); ++i) {
    if (graph[i].remaining == 0) ready.insert(i);
  }

  std::vector<Handler> ordered{};
  ordered.reserve(handlers.size());

  while (!ready.empty()) {
    const auto index{*ready.begin()};
    ready.erase(ready.begin());
    ordered.push_back(std::move(handlers[index]));

    for (const auto dependent : graph[index].dependents) {
      if (--graph[dependent].remaining == 0) {
        ready.insert(dependent);
      }
    }
  }

  if (ordered.size() != handlers.size()) {
    error = "handler dependency cycle blocks";

    for (std::size_t i{0}; i < graph.size(); ++i) {
      if (graph[i].remaining != 0) {
        error += ' ';
        error += handlers[i].type;
      }
    }

    return false;
  }

  handlers = std::move(ordered);
  return true;
}

const Structure* FindDocument(
    const SemanticModel& model, std::string_view name) {
  for (const auto& segment : model.namespace_segments) {
    if (!name.starts_with(segment)) return nullptr;

    name.remove_prefix(segment.size());
    if (!name.starts_with('.')) return nullptr;

    name.remove_prefix(1);
  }

  const auto it{std::ranges::find(model.structures, name, &Structure::name)};
  return it == model.structures.end() ? nullptr : &*it;
}

// Both the document and the registry outlive the coverage check.
using CollectionOwners = std::map<std::string_view, std::string_view>;

CollectionOwners FindCollections(
    const Structure& document, std::string_view collection) {
  CollectionOwners owners{};

  for (const auto& field : document.properties) {
    const auto* type{std::get_if<DeclaredType>(&field.type.definition)};
    if (type && QualifiedName(*type) == collection) {
      owners.emplace(field.name, "");
    }
  }

  return owners;
}

bool ClaimCollections(
    const Handler& handler, CollectionOwners& owners, std::string& error) {
  for (const auto& field : handler.fields) {
    const auto it{owners.find(field)};
    if (it == owners.end()) {
      error =
          Concatenate(handler.type, " references unknown collection: ", field);
      return false;
    }

    auto& owner{it->second};
    if (!owner.empty()) {
      error = Concatenate(
          field, " is handled by both ", owner, " and ", handler.type);
      return false;
    }

    owner = handler.type;
  }

  return true;
}

bool CheckCoverage(
    const Registry& registry, const SemanticModel& model, std::string& error) {
  const auto* document{FindDocument(model, registry.document)};
  if (!document) {
    error = Concatenate("missing handler document: ", registry.document);
    return false;
  }

  auto owners{FindCollections(*document, registry.collection)};
  for (const auto& handler : registry.handlers) {
    if (!ClaimCollections(handler, owners, error)) return false;
  }

  const auto missing{std::ranges::find_if(
      owners, [](const auto& entry) { return entry.second.empty(); })};
  if (missing != owners.end()) {
    error = Concatenate(
        "missing handler for ", registry.document, ".", missing->first);
    return false;
  }

  return true;
}

void WriteHandlerIncludes(const Registry& registry, std::ostream& output) {
  for (const auto& header : registry.headers) {
    output << "#include \"" << header << "\"\n";
  }

  output << '\n';
}

void WriteHandlerAlias(const Registry& registry, std::ostream& output) {
  output << "using " << registry.alias << " = " << registry.group << "<\n";

  for (std::size_t i{0}; i < registry.handlers.size(); ++i) {
    if (i != 0) output << ",\n";
    output << "    " << registry.handlers[i].type;
  }

  output << ">;\n";
}

class HandlerGenerator final : public CppHeaderGenerator {
 public:
  explicit HandlerGenerator(Registry registry)
      : registry_{std::move(registry)} {}

  bool Generate(
      const SemanticModel& model, std::string_view header_path,
      std::ostream& output, std::string& error) const override {
    error.clear();
    if (!CheckCoverage(registry_, model, error)) return false;

    const auto guard{GenerateIncludeGuard(header_path)};
    WriteHeader(guard, {}, output);

    WriteHandlerIncludes(registry_, output);
    WriteNamespaceOpening(registry_.namespace_segments, output);
    WriteHandlerAlias(registry_, output);
    WriteNamespaceClosing(registry_.namespace_segments, output);
    WriteFooter(guard, output);
    if (output) return true;

    error = "cannot write C++ handler registry";
    return false;
  }

 private:
  Registry registry_{};
};
}  // namespace

std::unique_ptr<Generator> CreateHandlerGenerator(
    std::span<const std::string> content, std::string& error) {
  Registry registry{};
  if (!LoadRegistry(content, registry, error)) return nullptr;
  if (!OrderHandlers(registry, error)) return nullptr;

  error.clear();
  return std::make_unique<HandlerGenerator>(std::move(registry));
}
}  // namespace cpp_detail
}  // namespace prism
