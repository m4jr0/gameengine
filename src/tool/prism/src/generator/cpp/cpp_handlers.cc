// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "cpp_detail.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <map>
#include <ostream>
#include <set>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "cpp_binding_utils.h"

namespace prism {
namespace cpp_detail {
namespace {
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

bool ParseQualifiedName(std::string_view name, std::string_view separator,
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

bool ReadNames(const toml::node* node, std::vector<std::string>& names) {
  const auto* array{node ? node->as_array() : nullptr};
  if (!array) return false;
  for (const auto& item : *array) {
    auto name{item.value<std::string>()};
    if (!name || !IsCppIdentifier(*name) ||
        std::find(names.begin(), names.end(), *name) != names.end())
      return false;
    names.push_back(std::move(*name));
  }
  return true;
}

bool ParseRegistry(const toml::table& table, Registry& registry, bool extension,
                   std::string& error) {
  // Additional binding files can supply game handlers without redefining
  // the target document or the C++ type that owns the dispatch.
  if (extension) {
    if (!ValidateKeys(table, {"include", "handlers"})) {
      error = "handler extensions only accept include and handlers";
      return false;
    }
  } else {
    if (!ValidateKeys(table, {"document", "collection", "namespace", "alias",
                              "template", "include", "handlers"})) {
      error = "unknown handler registry key";
      return false;
    }
    registry.document = table["document"].value_or("");
    registry.collection = table["collection"].value_or("");
    const auto scope{table["namespace"].value_or("")};
    registry.alias = table["alias"].value_or("");
    registry.group = table["template"].value_or("");
    if (!ParseQualifiedName(registry.document, ".") ||
        !ParseQualifiedName(registry.collection, ".") ||
        !ParseQualifiedName(scope, "::", &registry.namespace_segments) ||
        !IsCppIdentifier(registry.alias) || !IsCppIdentifier(registry.group)) {
      error = "invalid document, collection or C++ registry name";
      return false;
    }
  }

  const auto header{table["include"].value<std::string>()};
  const auto* entries{table["handlers"].as_array()};
  if (!header || !IsHeader(*header) || !entries || entries->empty()) {
    error = "expected an include and one or more [[handlers]] entries";
    return false;
  }
  registry.headers.push_back(*header);
  for (const auto& node : *entries) {
    const auto* entry{node.as_table()};
    if (!entry) {
      error = "expected a handler table";
      return false;
    }
    auto& handler{registry.handlers.emplace_back()};
    handler.type = (*entry)["type"].value_or("");
    if (!ValidateKeys(*entry, {"type", "fields", "after"}) ||
        !IsCppIdentifier(handler.type) ||
        !ReadNames(entry->get("fields"), handler.fields) ||
        handler.fields.empty() ||
        (entry->contains("after") &&
         !ReadNames(entry->get("after"), handler.after))) {
      error = "invalid handler type, fields or dependencies for '" +
              handler.type + "'";
      return false;
    }
  }
  return true;
}

// Resolve once at generation time. Declaration order breaks ties between
// ready handlers, independently of map iteration and compiler worker count.
bool OrderHandlers(Registry& registry, std::string& error) {
  auto& handlers{registry.handlers};
  std::map<std::string, std::size_t> indices{};
  for (std::size_t i{0}; i < handlers.size(); ++i) {
    if (!indices.emplace(handlers[i].type, i).second) {
      error = "duplicate handler: " + handlers[i].type;
      return false;
    }
  }

  std::vector<std::vector<std::size_t>> dependents(handlers.size());
  std::vector<std::size_t> remaining(handlers.size());
  std::set<std::size_t> ready{};
  for (std::size_t i{0}; i < handlers.size(); ++i) {
    for (const auto& dependency : handlers[i].after) {
      const auto it{indices.find(dependency)};
      if (it == indices.end()) {
        error = handlers[i].type + " depends on unknown handler " + dependency;
        return false;
      }
      dependents[it->second].push_back(i);
      ++remaining[i];
    }
    if (!remaining[i]) ready.insert(i);
  }

  std::vector<Handler> ordered{};
  ordered.reserve(handlers.size());
  while (!ready.empty()) {
    const auto index{*ready.begin()};
    ready.erase(ready.begin());
    ordered.push_back(std::move(handlers[index]));
    for (const auto dependent : dependents[index])
      if (--remaining[dependent] == 0) ready.insert(dependent);
  }
  if (ordered.size() != handlers.size()) {
    error = "handler dependency cycle blocks";
    for (std::size_t i{0}; i < remaining.size(); ++i)
      if (remaining[i]) error += " " + handlers[i].type;
    return false;
  }
  handlers = std::move(ordered);
  return true;
}

bool CheckCoverage(const Registry& registry, const SemanticModel& model,
                   std::string& error) {
  std::string prefix{};
  for (const auto& part : model.namespace_segments) prefix += part + ".";
  const auto document{std::find_if(
      model.structures.begin(), model.structures.end(), [&](const auto& type) {
        return prefix + type.name == registry.document;
      })};
  if (document == model.structures.end()) {
    error = "missing handler document: " + registry.document;
    return false;
  }

  std::map<std::string, std::string> owners{};
  for (const auto& field : document->properties) {
    const auto* type{std::get_if<DeclaredType>(&field.type)};
    if (type && QualifiedName(*type) == registry.collection)
      owners.emplace(field.name, "");
  }
  for (const auto& handler : registry.handlers) {
    for (const auto& field : handler.fields) {
      const auto it{owners.find(field)};
      if (it == owners.end()) {
        error = handler.type + " references unknown collection: " + field;
        return false;
      }
      if (!it->second.empty()) {
        error = field + " is handled by both " + it->second + " and " +
                handler.type;
        return false;
      }
      it->second = handler.type;
    }
  }
  for (const auto& [field, owner] : owners) {
    if (owner.empty()) {
      error = "missing handler for " + registry.document + "." + field;
      return false;
    }
  }
  return true;
}

class HandlerGenerator final : public CppHeaderGenerator {
 public:
  explicit HandlerGenerator(Registry registry)
      : registry_{std::move(registry)} {}

  bool Generate(const SemanticModel& model, std::string_view header_path,
                std::ostream& output, std::string& error) const override {
    error.clear();
    if (!CheckCoverage(registry_, model, error)) return false;

    const auto guard{MakeIncludeGuard(header_path)};
    WriteHeader(guard, {}, output);
    for (const auto& header : registry_.headers)
      output << "#include \"" << header << "\"\n";
    output << '\n';
    WriteNamespaceOpening(registry_.namespace_segments, output);
    output << "using " << registry_.alias << " = " << registry_.group << "<\n";
    for (std::size_t i{0}; i < registry_.handlers.size(); ++i) {
      if (i) output << ",\n";
      output << "    " << registry_.handlers[i].type;
    }
    output << ">;\n";
    WriteNamespaceClosing(registry_.namespace_segments, output);
    WriteFooter(guard, output);
    if (output) return true;
    error = "cannot write C++ handler registry";
    return false;
  }

 private:
  Registry registry_;
};
}  // namespace

std::unique_ptr<Generator> CreateHandlerGenerator(
    std::span<const std::string> content, std::string& error) {
  if (content.empty()) {
    error = "cpp-handlers requires a binding file";
    return nullptr;
  }
  Registry registry{};
  for (std::size_t i{0}; i < content.size(); ++i) {
    try {
      if (ParseRegistry(toml::parse(content[i]), registry, i != 0, error))
        continue;
    } catch (const toml::parse_error& exception) {
      error = exception.what();
    }
    error.insert(0, "handler bindings file " + std::to_string(i + 1) + ": ");
    return nullptr;
  }
  if (!OrderHandlers(registry, error)) return nullptr;
  error.clear();
  return std::make_unique<HandlerGenerator>(std::move(registry));
}
}  // namespace cpp_detail
}  // namespace prism
