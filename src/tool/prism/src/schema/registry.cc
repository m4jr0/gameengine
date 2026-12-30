// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/schema/registry.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "decode.h"
#include "prism/concatenate.h"
#include "prism/schema/format.h"

namespace prism {
namespace schema {
namespace {
using detail::Array;
using detail::Json;
using detail::Text;
using detail::ValidateIdentifier;

std::string_view LocalName(std::string_view name) {
  const auto dot{name.rfind('.')};
  return dot == std::string_view::npos ? name : name.substr(dot + 1);
}

void ValidateNamespace(std::string_view name) {
  while (!name.empty()) {
    const auto dot{name.find('.')};
    ValidateIdentifier(name.substr(0, dot), true);
    if (dot == std::string_view::npos) return;

    name.remove_prefix(dot + 1);
    if (name.empty()) throw std::runtime_error("invalid namespace");
  }
}

struct Module {
  std::string_view source{};
  Json document{};
  std::map<std::string_view, std::string_view> symbols{};

  void Declare(const std::string& name) {
    const auto local{LocalName(name)};
    ValidateIdentifier(local);
    if (!symbols.emplace(local, name).second) {
      throw std::runtime_error(Concatenate("duplicate symbol ", name));
    }
  }

  void RequireVisible(const std::string& name) const {
    const auto it{symbols.find(LocalName(name))};
    if (it == symbols.end() || it->second != name) {
      throw std::runtime_error(Concatenate("missing import for ", name));
    }
  }
};

// Eliminate dependencies iteratively, including those nested in generics.
template <typename Node>
class Dependencies {
 public:
  void Add(const Node* owner, const Node* dependency) {
    ++entries_[owner].pending;
    entries_[dependency].users.push_back(owner);
  }

  const Node* FindCycle() {
    std::vector<const Node*> ready{};

    for (const auto& [node, entry] : entries_) {
      if (!entry.pending) ready.push_back(node);
    }

    while (!ready.empty()) {
      const auto* node{ready.back()};
      ready.pop_back();

      for (const auto* user : entries_.at(node).users) {
        if (--entries_.at(user).pending == 0) {
          ready.push_back(user);
        }
      }
    }

    for (const auto& [node, entry] : entries_) {
      if (entry.pending) return node;
    }

    return nullptr;
  }

 private:
  struct Entry {
    std::size_t pending{0};
    std::vector<const Node*> users{};
  };
  std::map<const Node*, Entry> entries_{};
};

struct Definition {
  const Module* module{};
  const Json* declaration{};
};
}  // namespace

class Loader {
 public:
  explicit Loader(Registry& registry) : registry_{registry} {}

  void Load(std::span<const Source> sources) {
    for (const auto& primitive : kPrimitiveTypes) {
      auto& type{registry_.types_[primitive.spelling]};
      type.name = primitive.spelling;
      type.kind = Kind::Primitive;
      type.primitive = primitive.type;
    }

    // Keep documents stationary while indexing names and declarations.
    modules_.reserve(sources.size());
    for (const auto& source : sources) {
      context_ = source.name;
      auto& module{modules_.emplace_back()};
      module.source = source.name;
      module.document = detail::ParseDocument(source.json);
      Index(module);
    }

    for (auto& module : modules_) {
      context_ = module.source;
      ResolveImports(module);
      ResolveConstants(module);
    }

    if (const auto* module{imports_.FindCycle()}) {
      context_ = module->source;
      throw std::runtime_error("cyclic schema imports");
    }

    for (const auto& module : modules_) {
      ResolveStructures(module);
    }

    if (const auto* type{dependencies_.FindCycle()}) {
      context_ = Concatenate(
          definitions_.at(type->name).module->source, ": ", type->name);

      throw std::runtime_error("cyclic structure dependency");
    }
  }

  [[nodiscard]] const std::string& Context() const { return context_; }

 private:
  static void DecodeMetadata(const Json& declaration, Metadata& result) {
    if (!declaration.contains(keys::kMetadata)) return;

    const auto& metadata{declaration.at(keys::kMetadata)};
    if (!metadata.is_object()) {
      throw std::runtime_error("invalid or unsupported metadata");
    }

    for (const auto& [key, value] : metadata.items()) {
      if (!Metadata::IsValidKey(key) ||
          Text(value).find('\0') != std::string::npos) {
        throw std::runtime_error("invalid metadata entry");
      }

      result.entries.emplace(key, Text(value));
    }
  }

  void Index(Module& module) {
    const auto& ns{Text(module.document.at(keys::kNamespace))};
    ValidateNamespace(ns);

    const auto prefix{ns.empty() ? ns : Concatenate(ns, ".")};

    for (const auto* section :
         {keys::kExternalTypes, keys::kTypes, keys::kExternalConstants}) {
      for (const auto& declaration : Array(module.document, section)) {
        const auto& name{Text(declaration.at(keys::kName))};
        context_ = Concatenate(module.source, ": ", name);

        module.Declare(name);
        if (!name.starts_with(prefix) ||
            prefix.size() + LocalName(name).size() != name.size()) {
          throw std::runtime_error("declaration outside module namespace");
        }

        if (!definitions_.emplace(name, Definition{&module, &declaration})
                 .second) {
          throw std::runtime_error("duplicate declaration");
        }

        if (std::string_view{section} == keys::kExternalConstants) {
          registry_.constants_[name].name = name;
          continue;
        }

        auto& type{registry_.types_[name]};
        type.name = name;

        if (declaration.at(keys::kKind) == kStructKind) {
          DecodeMetadata(declaration, type.metadata);
        } else if (declaration.contains(keys::kMetadata)) {
          throw std::runtime_error("metadata requires a structure");
        }

        const bool external{std::string_view{section} == keys::kExternalTypes};
        if (!external && declaration.at(keys::kKind) == kEnumKind) {
          type.kind = Kind::Enum;
          detail::DecodeEnum(declaration, type);
          continue;
        }

        if (declaration.at(keys::kKind) !=
            (external ? kExternalKind : kStructKind)) {
          throw std::runtime_error("incorrect declaration kind");
        }

        if (external) {
          type.kind = Kind::External;
          detail::DecodeExternal(declaration, type);
        }
      }
    }
  }

  void ResolveImports(Module& module) {
    for (const auto* section : {keys::kImports, keys::kImportedConstants}) {
      for (const auto& imported : Array(module.document, section)) {
        const auto& name{Text(imported.at(keys::kName))};
        module.Declare(name);

        const auto it{definitions_.find(name)};
        if (it == definitions_.end()) {
          throw std::runtime_error(Concatenate("unresolved import ", name));
        }

        const auto& definition{it->second};
        const auto* type{registry_.FindType(name)};
        const bool constant{
            std::string_view{section} == keys::kImportedConstants};

        // Structure imports carry only their identity. External declarations
        // and constants also carry the signature seen by the compiler.
        const bool structure{type && type->kind == Kind::Structure};

        const bool compatible{
            structure ? imported.at(keys::kKind) == kStructKind
                      : imported == *definition.declaration};

        if (constant != (type == nullptr) || !compatible) {
          throw std::runtime_error(Concatenate("incompatible import ", name));
        }

        imports_.Add(&module, definition.module);
      }
    }
  }

  void ResolveConstants(const Module& module) {
    for (const auto& declaration :
         Array(module.document, keys::kExternalConstants)) {
      const auto& name{Text(declaration.at(keys::kName))};
      const auto& type_name{Text(declaration.at(keys::kType))};

      const auto* type{registry_.FindType(type_name)};
      if (!type ||
          type->kind == Kind::Structure ||
          type->enumeration ||
          !type->parameters.empty()) {
        throw std::runtime_error(
            Concatenate("invalid constant type for ", name));
      }

      if (!type->primitive) {
        module.RequireVisible(type_name);
      }

      registry_.constants_.at(name).type = type;
    }
  }

  void CheckReference(
      const Module& module, const Type& owner, const TypeReference& reference) {
    const auto* type{reference.definition};
    if (type->primitive) return;

    module.RequireVisible(type->name);

    if (type->kind == Kind::Structure) {
      dependencies_.Add(&owner, type);
    }

    for (const auto& argument : reference.arguments) {
      CheckReference(module, owner, argument);
    }
  }

  void ResolveStructures(const Module& module) {
    for (const auto& declaration : Array(module.document, keys::kTypes)) {
      auto& type{registry_.types_.at(Text(declaration.at(keys::kName)))};
      if (type.kind == Kind::Enum) continue;

      context_ = Concatenate(module.source, ": ", type.name);
      std::set<std::string_view> names{};

      for (const auto& field : Array(declaration, keys::kProperties)) {
        const auto& name{Text(field.at(keys::kName))};
        context_ = Concatenate(module.source, ": ", type.name, ".", name);
        ValidateIdentifier(name);

        if (!names.insert(name).second) {
          throw std::runtime_error("duplicate property");
        }

        auto& property{type.properties.emplace_back()};
        property.name = name;

        // The views in names refer to the schema document, which outlives
        // this pass even when the property vector grows.
        if (field.contains(keys::kAlias)) {
          const auto& alias{Text(field.at(keys::kAlias))};
          if (!PropertyAuthoring::IsValidAlias(alias) ||
              !names.insert(alias).second) {
            throw std::runtime_error("invalid or conflicting property alias");
          }

          property.authoring.alias = alias;
        }

        if (field.contains(keys::kRequired)) {
          const auto& required{field.at(keys::kRequired)};
          if (!required.is_boolean()) {
            throw std::runtime_error("expected boolean required flag");
          }

          property.authoring.is_required = required.get<bool>();
        }

        DecodeMetadata(field, property.metadata);

        property.type =
            detail::DecodeReference(field.at(keys::kType), registry_);

        CheckReference(module, type, property.type);

        if (field.contains(keys::kConstraints)) {
          property.constraints = detail::DecodeConstraints(
              field.at(keys::kConstraints), *property.type.definition);
        }

        if (!field.contains(keys::kDefault)) continue;

        property.default_value = detail::DecodeDefault(
            field.at(keys::kDefault), *property.type.definition, registry_);

        if (const auto* constant{
                std::get_if<const Constant*>(&property.default_value)}) {
          module.RequireVisible((*constant)->name);
        } else if (
            const auto* literal{
                std::get_if<PrimitiveValue>(&property.default_value)}) {
          detail::CheckNumeric(property.constraints, *literal);
        }
      }

      // References can point forward. Resolve them after all fields and
      // defaults.
      const auto& fields{Array(declaration, keys::kProperties)};
      for (std::size_t i{0}; i < fields.size(); ++i) {
        const auto& field{fields[i]};
        if (!field.contains(keys::kConstraints) ||
            !field.at(keys::kConstraints).contains(keys::kRelations)) {
          continue;
        }

        context_ = Concatenate(
            module.source, ": ", type.name, ".", type.properties[i].name);

        detail::DecodeRelationships(
            field.at(keys::kConstraints), type, type.properties[i]);
      }
    }
  }

  Registry& registry_{};
  std::string context_{};
  std::vector<Module> modules_{};
  std::map<std::string_view, Definition> definitions_{};
  Dependencies<Module> imports_{};
  Dependencies<Type> dependencies_{};
};

bool Registry::Load(std::span<const Source> sources, std::string& error) {
  Registry next{};
  Loader loader{next};

  try {
    loader.Load(sources);
  } catch (const std::exception& exception) {
    error = Concatenate(loader.Context(), ": ", exception.what());
    return false;
  }

  types_.swap(next.types_);
  constants_.swap(next.constants_);
  error.clear();

  return true;
}

const Type* Registry::FindType(std::string_view name) const {
  const auto it{types_.find(name)};
  return it == types_.end() ? nullptr : &it->second;
}

const Constant* Registry::FindConstant(std::string_view name) const {
  const auto it{constants_.find(name)};
  return it == constants_.end() ? nullptr : &it->second;
}

const Property* Type::FindProperty(std::string_view name) const {
  const auto it{std::ranges::find(properties, name, &Property::name)};
  return it == properties.end() ? nullptr : &*it;
}
}  // namespace schema
}  // namespace prism
