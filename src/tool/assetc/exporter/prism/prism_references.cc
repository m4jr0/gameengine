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
#include <string_view>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "asset_utils.h"
#include "comet/core/reflection/reflection.h"
#include "comet/data/scene/scene_entity_id.h"
#include "exporter/prism/comet_bindings.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using Json = nlohmann::json;
using prism::schema::Type;
using prism::schema::TypeReference;
constexpr schar kModelKind[]{"model"};
constexpr auto* kSceneEntityIdName{
    reflection::ReflectionTraits<scene::SceneEntityId>::kPrismName};

bool IsArray(const Type& type) {
  return type.kind == prism::schema::Kind::External &&
         (type.name == "comet.Array" || type.name == "comet.StaticArray");
}

bool IsAssetPath(const TypeReference& field) {
  const auto* element{&field};
  while (IsArray(*element->definition)) {
    if (element->arguments.empty()) return false;
    element = &element->arguments.front();
  }
  return element->definition->kind == prism::schema::Kind::External &&
         element->definition->name == "comet.TString";
}

struct ReferenceVisitor {
  AssetReferences* assets;
  const EntityReferenceVisitor& visit_entity;
  std::string& error;
  usize remaining{GetCometValueCodec().max_values};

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
    if (depth > GetCometValueCodec().max_depth || remaining == 0) {
      error = "reference traversal limit exceeded";
      return false;
    }
    --remaining;
    const auto& type{*field.definition};
    if (IsArray(type)) {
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
          !IsArray(*element.definition))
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
    const prism::schema::Registry& registry, std::string& error) {
  for (const auto& [name, type] : registry.Types()) {
    if (type.metadata.Find(kAssetReferenceKey)) {
      error = name + ": asset.ref belongs on a property";
      return false;
    }
    for (const auto& field : type.properties) {
      const auto* kind{field.metadata.Find(kAssetReferenceKey)};
      if (!kind) continue;
      if ((*kind && std::string_view{kind} != kModelKind) ||
          !IsAssetPath(field.type)) {
        error =
            name + "." + field.name + ": invalid asset.ref kind or path type";
        return false;
      }
    }
  }
  return true;
}

AssetReferences::AssetReferences(const TString& root, Json& metadata)
    : root_{root}, inputs_{metadata[kAssetInputsKey]} {
  inputs_ = Json::object();
}

bool AssetReferences::Track(
    const Json& path, const schar* kind, std::string& error) {
  const bool model{std::string_view{kind} == kModelKind};
  if (!path.is_string() || (*kind && !model)) {
    error = "expected an asset path and a supported asset kind";
    return false;
  }
  const auto& name{path.get_ref<const std::string&>()};
  if (inputs_.contains(name) && (!model || models_.contains(name))) return true;
  const auto file{TrackAssetInput(root_, name, inputs_)};
  if (file.IsEmpty() || (model && !IsModelAssetExtension(GetExtension(file)))) {
    error = "missing or invalid asset: " + name;
    return false;
  }
  if (model) models_.insert(name);
  return true;
}

bool VisitPrismReferences(
    const Type& type, Json& source, AssetReferences* assets,
    const EntityReferenceVisitor& visit_entity, std::string& error) {
  ReferenceVisitor visitor{assets, visit_entity, error};
  return visitor.Visit(type, source, 0);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
