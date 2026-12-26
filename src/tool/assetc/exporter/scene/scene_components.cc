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
////////////////////////////////////////////////////////////////////////////////

#include "exporter/prism/prism_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
bool SceneComponents::Load(
    const TString& root, const nlohmann::json& paths,
    memory::Allocator* allocator, nlohmann::json& metadata) {
  std::string error{};
  if (PrismExporter::LoadSchemas(
          root, paths, allocator, registry_, metadata, error))
    return true;
  COMET_LOG_ERROR(
      LoggerType::External, "SceneComponents::Load",
      "invalid component schemas", "error", error.c_str());
  return false;
}

bool SceneComponents::Read(
    scene::SceneEntityId owner, const std::string& name,
    const nlohmann::json& value) {
  auto& row{tables_[name].emplace_back()};
  row.owner = owner;
  std::string error{};
  if (!PrismExporter::EncodeValue(registry_, name, value, row.bytes, error)) {
    COMET_LOG_ERROR(
        LoggerType::External, "SceneComponents::Read", "invalid component",
        "type", name.c_str(), "error", error.c_str());
    return false;
  }
  return true;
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
