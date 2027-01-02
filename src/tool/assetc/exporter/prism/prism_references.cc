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
#include "exporter/exporter_registry.h"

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

bool IsAssetPath(
    const prism::schema::ValueCodec& codec, const TypeReference& field) {
  const auto* element{&field};
  while (IsArray(codec, *element->definition)) {
    if (element->arguments.empty()) return false;
    element = &element->arguments.front();
  }
  return element->definition->kind == prism::schema::Kind::External &&
         element->definition->name == "comet.TString";
}

struct ReferenceVisitor {
  const prism::schema::ValueCodec& codec;
  AssetReferences* assets;
  const EntityReferenceVisitor& visit_entity;
  std::string& error;
  usize remaining{codec.max_values};

  bool Visit(const Type& type, Json& source, usize depth) {
    for (const auto& property : type.properties) {
      const auto& key{property.GetAuthoredName()};
      const auto it{source.find(key)};
      if (it == source.end()) continue;
      const auto* kind{property.metadata.Find(kAssetReferenceKey)};
      if (!VisitField(property.type, *it, kind, depth + 1)) {
        error = type.name + "." + key + ": " + error;
        return false;
      }
    }
    return true;
  }

  bool VisitField(
      const TypeReference& field, Json& value, const schar* kind, usize depth) {
    // Match the codec's traversal limits even before the record is decoded.
    if (depth > codec.max_depth || remaining == 0) {
      error = "reference traversal limit exceeded";
      return false;
    }
    --remaining;
    const auto& type{*field.definition};
    if (IsArray(codec, type)) {
      if (!value.is_array() ||
          field.arguments.empty() ||
          !field.arguments.front().definition) {
        error = "expected an array";
        return false;
      }
      // Primitive buffers can be large and cannot contain references.
      const auto& element{field.arguments.front()};
      if (!kind &&
          element.definition->kind != prism::schema::Kind::Structure &&
          !IsArray(codec, *element.definition))
        return true;
      for (auto& item : value)
        if (!VisitField(element, item, kind, depth + 1)) return false;
      return true;
    }

    if (kind) return !assets || assets->Track(value, kind, error);
    if (type.name == kSceneEntityIdName && visit_entity) {
      if (visit_entity(value)) return true;
      error = "invalid scene entity reference";
      return false;
    }
    if (type.kind == prism::schema::Kind::Structure)
      return Visit(type, value, depth);
    return true;
  }
};
}  // namespace

bool ValidateReferenceMetadata(
    const prism::schema::Registry& registry, const ExporterRegistry& exporters,
    std::string& error) {
  for (const auto& [name, type] : registry.Types()) {
    if (type.metadata.Find(kAssetReferenceKey)) {
      error = name + ": asset.ref belongs on a property";
      return false;
    }
    for (const auto& field : type.properties) {
      const auto* kind{field.metadata.Find(kAssetReferenceKey)};
      if (!kind) continue;
      if (*kind && !exporters.FindByKind(kind)) {
        error = name + "." + field.name + ": unknown asset.ref kind: " + kind;
        return false;
      }
      if (!IsAssetPath(exporters.GetBindings().codec, field.type)) {
        error = name + "." + field.name + ": invalid asset.ref path type";
        return false;
      }
    }
  }
  return true;
}

AssetReferences::AssetReferences(
    const TString& root, const ExporterRegistry& exporters, Json& metadata)
    : root_{root}, exporters_{exporters}, inputs_{metadata[kAssetInputsKey]} {
  if (inputs_.is_null()) inputs_ = Json::object();
}

bool AssetReferences::Track(
    const Json& path, const schar* kind, std::string& error) {
  if (!path.is_string()) {
    error = "expected an asset path";
    return false;
  }

  const auto& name{path.get_ref<const std::string&>()};
  const auto* expected{exporters_.FindByKind(kind)};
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

  if (exporters_.FindByExtension(GetExtension(file)) != expected) {
    error = std::string{"expected a "} + kind + " asset: " + name;
    return false;
  }

  checked_kinds_.emplace(name, expected);
  return true;
}

bool VisitPrismReferences(
    const prism::schema::ValueCodec& codec, const Type& type, Json& source,
    AssetReferences* assets, const EntityReferenceVisitor& visit_entity,
    std::string& error) {
  ReferenceVisitor visitor{codec, assets, visit_entity, error};
  return visitor.Visit(type, source, 0);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
