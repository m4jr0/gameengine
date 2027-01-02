// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/prism/prism_references.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "asset_utils.h"
#include "comet/core/reflection/reflection.h"
#include "comet/data/scene/scene_entity_id.h"
#include "comet/tool/assetc/asset_types.h"
#include "exporter/exporter_registry.h"
#include "exporter/prism/comet_bindings.h"
#include "exporter/prism/prism_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;
using prism::schema::Type;
using prism::schema::TypeReference;
constexpr auto* kSceneEntityIdName{
    reflection::ReflectionTraits<scene::SceneEntityId>::kPrismName};

bool IsArray(const prism::schema::ValueCodec& codec, const Type& type) {
  if (type.kind != prism::schema::Kind::External) return false;
  const auto it{codec.layouts.find(type.name)};
  if (it == codec.layouts.end()) return false;
  const auto* container{
      std::get_if<prism::schema::Container>(&it->second.layout)};
  return container && (*container == prism::schema::Container::Array ||
                       *container == prism::schema::Container::FixedArray);
}

bool ResolveTarget(
    const TypeReference& reference, std::optional<asset::AssetType>& target) {
  using prism::schema::Kind;
  if (reference.definition->kind != Kind::External ||
      reference.arguments.size() != 1 ||
      reference.HasConstrainedArguments()) {
    return false;
  }

  const auto& argument{reference.arguments.front()};
  if (!argument.definition || argument.value || !argument.arguments.empty()) {
    return false;
  }

  const auto& type{*argument.definition};
  if (type.kind == Kind::External && type.name == kAnyAssetName) {
    return true;
  }
  if (type.kind != Kind::External && type.kind != Kind::Structure) return false;

  target = asset::AssetType{
      type.name, type.kind == Kind::Structure
                     ? asset::AssetTypeKind::PrismRecord
                     : asset::AssetTypeKind::Native};
  return IsValidAssetType(*target);
}
}  // namespace

bool ReferenceSchema::Describe(
    const prism::schema::Property& property, const ExporterRegistry& exporters,
    Field& field, std::string& error) {
  field.property = &property;
  const auto* leaf{&property.type};
  while (IsArray(exporters.GetBindings().codec, *leaf->definition)) {
    if (leaf->arguments.empty() || !leaf->arguments.front().definition) {
      error = "missing array element type";
      return false;
    }
    ++field.dimensions;
    leaf = &leaf->arguments.front();
  }

  field.element = leaf->definition;
  const auto& type{*field.element};
  const auto* kind{property.metadata.Find(kAssetReferenceKey)};
  if (type.name == kAssetRefName) {
    if (kind) {
      error =
          "AssetRef already declares its target, remove @meta(\"asset.ref\")";
      return false;
    }
    if (!ResolveTarget(*leaf, field.target)) {
      error = "expected a named asset type or Prism record in AssetRef<T>";
      return false;
    }
    field.kind = Kind::Asset;
  } else if (kind) {
    if (*kind && !exporters.FindByKind(kind)) {
      error = std::string{"unknown asset.ref kind: "} + kind;
      return false;
    }
    if (type.kind != prism::schema::Kind::External ||
        type.name != "comet.TString") {
      error = "invalid asset.ref path type";
      return false;
    }
    field.kind = Kind::LegacyPath;
    field.exporter_kind = kind;
  } else if (type.name == kSceneEntityIdName) {
    field.kind = Kind::Entity;
  } else if (type.kind == prism::schema::Kind::Structure) {
    field.kind = Kind::Record;
  }
  return true;
}

bool ReferenceSchema::Build(
    const prism::schema::Registry& registry, const ExporterRegistry& exporters,
    std::string& error) {
  codec_ = &exporters.GetBindings().codec;
  records_.clear();
  for (const auto& [name, type] : registry.Types()) {
    if (type.metadata.Find(kAssetReferenceKey)) {
      error = name + ": asset.ref belongs on a property";
      return false;
    }
    if (type.kind != prism::schema::Kind::Structure) continue;
    auto& fields{records_[&type]};
    fields.reserve(type.properties.size());
    for (const auto& property : type.properties) {
      if (!Describe(property, exporters, fields.emplace_back(), error)) {
        error = name + "." + property.GetAuthoredName() + ": " + error;
        return false;
      }
    }
  }
  return true;
}

struct ReferenceSchema::Visitor {
  const ReferenceSchema& schema;
  AssetReferences* assets;
  const EntityReferenceVisitor& visit_entity;
  std::string& error;
  usize remaining{schema.codec_->max_values};
  std::string path{};

  bool Record(const Type& type, Json& source, usize depth) {
    for (const auto& field : schema.records_.at(&type)) {
      const auto& key{field.property->GetAuthoredName()};
      const auto it{source.find(key)};
      if (it == source.end()) continue;
      if (!VisitField(field, *it, field.dimensions, depth + 1)) {
        // Construct diagnostic paths only on failure, using authored aliases.
        path.insert(0, "." + key);
        return false;
      }
    }
    return true;
  }

  bool VisitField(
      const Field& field, Json& value, usize dimensions, usize depth) {
    if (depth > schema.codec_->max_depth || remaining == 0) {
      error = "reference traversal limit exceeded";
      return false;
    }
    --remaining;

    if (dimensions != 0) {
      if (!value.is_array()) {
        error = "expected an array";
        return false;
      }
      // Leave primitive buffers to the codec. Entity and asset references
      // both need a visit even when the element is a native type.
      if (dimensions == 1 && field.kind == Kind::Value) return true;
      for (usize i{0}; i < value.size(); ++i) {
        if (!VisitField(field, value[i], dimensions - 1, depth + 1)) {
          path.insert(0, "[" + std::to_string(i) + "]");
          return false;
        }
      }
      return true;
    }

    switch (field.kind) {
      case Kind::Value:
        return true;
      case Kind::Record:
        return Record(*field.element, value, depth);
      case Kind::Entity:
        if (!visit_entity || visit_entity(value)) return true;
        error = "invalid scene entity reference";
        return false;
      case Kind::LegacyPath:
        return !assets || assets->Track(value, field.exporter_kind, error);
      case Kind::Asset:
        if (!assets) return true;
        if (!value.is_string()) {
          error = "expected a string for AssetRef";
          return false;
        }
        const auto& name{value.get_ref<const std::string&>()};
        return name.empty() || assets->Track({name, field.target}, error);
    }
    return false;
  }
};

bool ReferenceSchema::Visit(
    const Type& type, Json& source, AssetReferences* assets,
    const EntityReferenceVisitor& visit_entity, std::string& error) const {
  Visitor visitor{*this, assets, visit_entity, error};
  if (visitor.Record(type, source, 0)) return true;
  error = type.name + visitor.path + ": " + error;
  return false;
}

AssetReferences::AssetReferences(
    const TString& root, ResourceFilesContext& context)
    : context_{context},
      root_{root},
      inputs_{context.asset_descr.metadata[kAssetInputsKey]},
      types_{context.asset_descr.metadata[kAssetInputTypesKey]} {
  if (inputs_.is_null()) inputs_ = Json::object();
  types_ = Json::object();
}

bool AssetReferences::Track(
    const Json& path, const schar* kind, std::string& error) {
  if (!path.is_string()) {
    error = "expected an asset path";
    return false;
  }

  const auto& name{path.get_ref<const std::string&>()};
  const auto* expected{context_.exporters.FindByKind(kind)};
  if (*kind && !expected) {
    error = std::string{"unknown asset.ref kind: "} + kind;
    return false;
  }

  // An untyped reference only needs a dependency stamp. A later typed use
  // of the same file must still check which exporter owns its extension.
  if (!expected && inputs_.contains(name)) return true;
  if (expected) {
    const auto checked{checked_kinds_.find(name)};
    if (checked != checked_kinds_.end() && checked->second == expected) {
      return true;
    }
  }

  const auto file{TrackAssetInput(root_, name, inputs_)};
  if (file.IsEmpty()) {
    error = "missing or invalid asset: " + name;
    return false;
  }
  if (!expected) return true;

  if (context_.exporters.FindByExtension(GetExtension(file)) != expected) {
    error = std::string{"expected a "} + kind + " asset: " + name;
    return false;
  }

  checked_kinds_.emplace(name, expected);
  return true;
}

namespace {
// A dynamic source obtains its record name from the file. The other
// two identities are fixed by the exporter declaration.
constexpr auto kNative{"native"};
constexpr auto kRecord{"record"};
constexpr auto kDynamic{"dynamic"};

const char* SourceKind(const AssetTypes& types) {
  if (types.source_from_record) return kDynamic;
  return types.source.kind == asset::AssetTypeKind::Native ? kNative : kRecord;
}
}  // namespace

bool AssetReferences::AreTypesCurrent(
    const ExporterRegistry& exporters, const Json& metadata) {
  const auto types{metadata.find(kAssetInputTypesKey)};
  if (types == metadata.end()) return true;
  if (!types->is_object() || !metadata.contains(kAssetInputsKey)) return false;

  // Source and schema stamps cover record changes. Recheck exporter
  // declarations too, since a game can change them without editing a file.
  for (const auto& [path, saved] : types->items()) {
    if (!metadata[kAssetInputsKey].contains(path)) return false;
    const auto current{
        exporters.GetAssetTypes(GetExtension(GetPathFromUtf8(path.c_str())))};
    if (!current.HasSource() || !saved.is_object() || saved.size() != 1)
      return false;
    const auto name{saved.find(SourceKind(current))};
    if (name == saved.end() || !name->is_string()) return false;
    if (current.source_from_record) {
      const asset::AssetType root{
          name->get_ref<const std::string&>(),
          asset::AssetTypeKind::PrismRecord};
      if (!IsValidAssetType(root)) return false;
    } else if (*name != current.source.name) {
      return false;
    }
  }
  return true;
}

bool AssetReferences::Inspect(
    const std::string& path, Json& identity, std::string& error) {
  if (!IsRelativeAssetPath(path)) {
    error = "expected a canonical asset-relative path";
    return false;
  }
  const auto file{TrackAssetInput(root_, path, inputs_)};
  if (file.IsEmpty()) {
    error = "missing or invalid asset: " + path;
    return false;
  }
  const auto types{context_.GetAssetTypes(GetPathFromUtf8(path.c_str()))};
  if (!types.HasSource()) {
    error = "no declared asset type for " + path;
    return false;
  }

  if (types.source_from_record) {
    std::string name{};
    if (!PrismExporter::InspectRecord(file, root_, context_, name, error)) {
      error = path + ": " + error;
      return false;
    }
    identity[kDynamic] = std::move(name);
  } else {
    identity[SourceKind(types)] = types.source.name;
  }
  return true;
}

bool AssetReferences::Track(
    const TypedAssetReference& reference, std::string& error) {
  // Cache the actual identity, never just a successful match. Every use
  // must satisfy its own target, including uses after an unrestricted one.
  auto& saved{types_[reference.path]};
  if (saved.is_null() && !Inspect(reference.path, saved, error)) return false;
  if (!reference.target) return true;

  const auto entry{saved.begin()};
  const asset::AssetType actual{
      entry->get_ref<const std::string&>(),
      entry.key() == kNative ? asset::AssetTypeKind::Native
                             : asset::AssetTypeKind::PrismRecord};
  const AssetTypes resolved{.source = actual};
  if (resolved.CheckSource(*reference.target) ==
      AssetCompatibility::Compatible) {
    return true;
  }
  if (actual.name == reference.target->name) {
    error = "native asset and Prism record share the name " +
            std::string{actual.name} +
            " but are distinct types at " +
            reference.path;
    return false;
  }
  error = "expected " +
          std::string{reference.target->name} +
          ", found " +
          std::string{actual.name} +
          " at " +
          reference.path;
  return false;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
