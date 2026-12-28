// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/scene_components.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "exporter/prism/prism_exporter.h"
#include "exporter/scene/scene_reader.h"
#include "prism/schema/format.h"

namespace comet {
namespace tool {
namespace assetc {
bool SceneComponents::Load(
    const TString& root, const nlohmann::json& paths,
    memory::Allocator* allocator, nlohmann::json& metadata) {
  std::string error{};
  if (PrismExporter::LoadSchemas(
          root, paths, allocator, registry_, metadata, error) &&
      RegisterComponents(error))
    return true;
  COMET_LOG_ERROR(
      LoggerType::External, "SceneComponents::Load",
      "invalid component schemas", "error", error.c_str());
  return false;
}

bool SceneComponents::RegisterComponents(std::string& error) {
  has_entity_ids_ =
      registry_.FindType(
          reflection::ReflectionTraits<scene::SceneEntityId>::kPrismName) !=
      nullptr;
  components_.clear();
  for (const auto& [name, type] : registry_.Types()) {
    if (type.kind != prism::schema::Kind::Structure) continue;
    const auto* alias{type.metadata.Find(kSceneComponentKey)};

    // Older schemas predate registration and used the qualified type name.
    if (!alias) {
      if (type.format_version >= prism::schema::kRecordMetadataVersion ||
          !resource::IsValidGameComponentName(name.data(), name.size()))
        continue;
      components_.emplace(name, &type);
      continue;
    }

    const std::string key{*alias ? alias : name};
    if (!resource::IsValidGameComponentName(name.data(), name.size()) ||
        !resource::IsValidGameComponentName(key.data(), key.size()) ||
        !prism::Metadata::IsValidKey(key)) {
      error = "invalid scene component registration: " + name + " as " + key;
      return false;
    }
    if ((key != name && registry_.FindType(key)) ||
        !components_.emplace(key, &type).second) {
      error = "conflicting scene component key: " + key;
      return false;
    }
  }
  return true;
}

bool SceneComponents::Read(
    scene::SceneEntityId owner, const std::string& name, nlohmann::json& value,
    AssetReferences* inputs, std::string& error) {
  const auto it{components_.find(name)};
  if (it == components_.end()) {
    error = "unregistered scene component: " + name;
    return false;
  }

  const auto& type{*it->second};
  // Keep nested prefab source editable until overrides and remapping finish.
  // The dynamic codec expects the two numeric words of a SceneEntityId.
  nlohmann::json scratch{};
  const bool preserve{!inputs && has_entity_ids_};
  if (preserve) scratch = value;
  auto& source{preserve ? scratch : value};
  const auto encode_id{[this](nlohmann::json& field) {
    scene::SceneEntityId id{scene::kInvalidSceneEntityId};
    if (!ReadSceneEntityId(field, id)) return false;
    references_.emplace(id.high, id.low);
    field = {{"high", id.high}, {"low", id.low}};
    return true;
  }};
  if (!VisitPrismReferences(type, source, inputs, encode_id, error))
    return false;

  Row row{.owner = owner};
  if (!PrismExporter::EncodeValue(type, source, row.bytes, error)) return false;
  // Nested prefab checks enforce the same encoding limits, but only the
  // final expanded document needs to retain the encoded rows.
  if (inputs) tables_[type.name].push_back(std::move(row));
  return true;
}

bool SceneComponents::Remap(
    nlohmann::json& components, const EntityReferenceVisitor& remap) const {
  if (!has_entity_ids_ || components_.empty()) return true;
  for (auto& [key, value] : components.items()) {
    const auto it{components_.find(key)};
    if (it == components_.end()) continue;
    std::string error{};
    if (!VisitPrismReferences(*it->second, value, nullptr, remap, error)) {
      COMET_LOG_ERROR(
          LoggerType::External, "SceneComponents::Remap",
          "invalid prefab reference", "error", error.c_str());
      return false;
    }
  }
  return true;
}

bool SceneComponents::ValidateReferences(const scene::SceneDocument& document) {
  // Forward links are valid. Check membership only once every ID is known.
  for (const auto& entity : document.entities) {
    if (references_.empty()) return true;
    references_.erase({entity.id.high, entity.id.low});
  }
  if (references_.empty()) return true;
  const auto& [high, low]{*references_.begin()};
  const scene::SceneEntityId missing{high, low};
  COMET_LOG_ERROR(
      LoggerType::External, "SceneComponents::ValidateReferences",
      "missing entity", "entity_id", missing);
  return false;
}

void SceneComponents::Cook(
    resource::SceneResource& scene, memory::Allocator* allocator) {
  if (tables_.empty()) return;
  Map<scene::SceneEntityId, u32> indices{allocator};
  indices.Reserve(scene.entities.GetSize());
  for (u32 i{0}; i < scene.entities.GetSize(); ++i)
    indices.Set(scene.entities[i].id, i);

  scene.components.Reserve(tables_.size());
  for (auto& [name, rows] : tables_) {
    usize size{0};
    for (auto& row : rows) {
      row.index = indices.Get(row.owner);
      size += row.bytes.size();
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
      return a.index < b.index;
    });
    auto& table{scene.components.EmplaceLast()};
    table.type_name = Array<u8>::FromData(
        allocator, reinterpret_cast<const u8*>(name.data()), name.size());
    table.entity_indices = Array<u32>::WithCapacity(allocator, rows.size());
    table.data = Array<u8>::WithCapacity(allocator, size);
    for (const auto& row : rows) {
      table.entity_indices.PushLast(row.index);
      if (!row.bytes.empty())
        table.data.PushFromRange(row.bytes.data(), row.bytes.size());
    }
  }
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
