// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/scene_reader.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <utility>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/logger/logger.h"
#include "comet/core/reflection/reflection.h"
#include "comet/core/string/c_string.h"
#include "comet/core/type_trait.h"
#include "comet/data/light/light_label.h"
#include "comet/data/scene/scene_entity_id.h"
#include "exporter/scene/scene_components.h"
#include "exporter/scene/scene_keys.h"
#include "json_field.h"

namespace comet {
namespace tool {
namespace assetc {
using Json = nlohmann::json;

bool ReadSceneEntityId(const Json& value, scene::SceneEntityId& id) {
  if (!value.is_string()) return false;
  const auto& str{value.get_ref<const Json::string_t&>()};
  return scene::TryParseSceneEntityId(str.data(), str.size(), id);
}

namespace {
constexpr schar kReaderLabel[]{"SceneExporter::ReadDocument"};

// Prism owns field names, types and defaults. Only the scene file's public
// spellings and mandatory fields differ from the generated records.
struct AuthoredField {
  const schar* key;
  bool required{false};
};

AuthoredField GetAuthoredField(const schar* name) {
  constexpr schar kAssetPath[]{"asset_path"};
  constexpr schar kSkeletonEntityId[]{"skeleton_entity_id"};
  constexpr schar kLoopMode[]{"loop_mode"};
  constexpr schar kIsMain[]{"is_main"};

  if (AreStringsEqual(name, kAssetPath)) return {scene_key::kAsset, true};
  if (AreStringsEqual(name, kSkeletonEntityId)) {
    return {scene_key::kSkeletonReference, true};
  }
  if (AreStringsEqual(name, kLoopMode)) return {scene_key::kLoop};
  if (AreStringsEqual(name, kIsMain)) return {scene_key::kMain};

  const bool required{
      AreStringsEqual(name, scene_key::kClip) ||
      AreStringsEqual(name, scene_key::kMeshId)};
  return {name, required};
}

bool ReadLightType(const Json& value, u8& out) {
  if (!value.is_string()) return false;
  const auto& name{value.get_ref<const Json::string_t&>()};
  for (const auto& entry : light::kLightTypeNames) {
    if (name == entry.name) {
      out = ToUnderlying(entry.type);
      return true;
    }
  }
  return false;
}

struct BuiltInReader {
  const Json& value;
  scene::SceneEntityId owner;
  memory::Allocator* allocator;
  std::set<Json::string_t>* model_paths;
  std::string& error;

  template <typename T>
  bool Decode(const Json& field, const schar* key, T& out) const {
    if constexpr (is_same_v<T, TString>) {
      if (!ReadJsonField(field, out, allocator)) return false;
      if (model_paths && AreStringsEqual(key, scene_key::kAsset))
        model_paths->insert(field.get_ref<const Json::string_t&>());
      return true;
    } else if constexpr (is_same_v<T, scene::SceneEntityId>) {
      return ReadSceneEntityId(field, out);
    } else if constexpr (is_same_v<T, u8>) {
      if (AreStringsEqual(key, scene_key::kType))
        return ReadLightType(field, out);
      bool loop{false};
      if (!AreStringsEqual(key, scene_key::kLoop) ||
          !ReadJsonField(field, loop)) {
        return false;
      }
      constexpr u8 kOnce{1};
      constexpr u8 kLoop{2};
      out = loop ? kLoop : kOnce;
      return true;
    } else {
      return ReadJsonField(field, out);
    }
  }

  template <typename Entry>
  bool Read(Array<Entry>& table) const {
    if (!value.is_object()) {
      error = "expected a component object";
      return false;
    }

    Entry entry{};
    entry.entity_id = owner;
    usize matched{0};
    reflection::ForEachProperty<decltype(entry.data)>(
        [&](const auto& property) {
          if (!error.empty()) return;
          const auto field{GetAuthoredField(property.name)};
          const auto it{value.find(field.key)};
          if (it == value.end()) {
            if (field.required)
              error = std::string{"missing field "} + field.key;
            return;
          }

          if (!Decode(*it, field.key, entry.data.*property.member)) {
            error = std::string{"invalid field "} + field.key;
            return;
          }
          ++matched;
        });
    if (!error.empty()) return false;
    if (matched != value.size()) {
      error = "unknown component field";
      return false;
    }

    table.PushLast(std::move(entry));
    return true;
  }
};

bool ReadComponent(
    const std::string& name, const Json& value, scene::SceneEntityId owner,
    scene::SceneDocument& document, memory::Allocator* allocator,
    std::set<Json::string_t>* model_paths, SceneComponents& custom,
    std::string& error) {
  const BuiltInReader reader{value, owner, allocator, model_paths, error};
  if (name == scene_key::kTransform) return reader.Read(document.transforms);
  if (name == scene_key::kStaticModel)
    return reader.Read(document.static_models);
  if (name == scene_key::kMesh) return reader.Read(document.meshes);
  if (name == scene_key::kSkeleton) return reader.Read(document.skeletons);
  if (name == scene_key::kSkinnedMesh)
    return reader.Read(document.skinned_meshes);
  if (name == scene_key::kAnimation) return reader.Read(document.animations);
  if (name == scene_key::kLight) return reader.Read(document.lights);
  if (name == scene_key::kCamera) return reader.Read(document.cameras);
  return resource::IsValidGameComponentName(name.data(), name.size()) &&
         custom.Read(owner, name, value, error);
}
}  // namespace

bool ReadSceneDocument(
    CTStringView path, const Json& value, scene::SceneDocument& document,
    memory::Allocator* allocator, std::set<Json::string_t>* model_paths,
    SceneComponents& custom) {
  // The expander has already checked the envelope and bounded the rows.
  if (value.contains(scene_key::kName) &&
      !ReadJsonField(value[scene_key::kName], document.name, allocator))
    return false;
  document.entities.Reserve(value[scene_key::kEntities].size());
  for (const auto& raw : value[scene_key::kEntities]) {
    if (!HasOnlyJsonKeys(
            raw, {scene_key::kId, scene_key::kParent, scene_key::kName,
                  scene_key::kComponents}) ||
        !raw.contains(scene_key::kId))
      return false;
    scene::SceneEntity entity{};
    if (!ReadSceneEntityId(raw[scene_key::kId], entity.id)) return false;
    if (raw.contains(scene_key::kParent) &&
        !raw[scene_key::kParent].is_null() &&
        !ReadSceneEntityId(raw[scene_key::kParent], entity.parent_id))
      return false;
    if (raw.contains(scene_key::kName) &&
        !ReadJsonField(raw[scene_key::kName], entity.name, allocator))
      return false;
    if (raw.contains(scene_key::kComponents)) {
      const auto& components{raw[scene_key::kComponents]};
      if (!components.is_object()) return false;
      for (const auto& [name, component] : components.items()) {
        std::string error{};
        if (!ReadComponent(
                name, component, entity.id, document, allocator, model_paths,
                custom, error)) {
          COMET_LOG_ERROR(
              LoggerType::External, kReaderLabel, "invalid component",
              "asset_path", path, "component", name.c_str(), "entity_id",
              entity.id, "error",
              error.empty() ? "unknown component or invalid value"
                            : error.c_str());
          return false;
        }
      }
    }
    document.entities.PushLast(std::move(entity));
  }

  return true;
}

bool ReportSceneValidationError(
    CTStringView path, const scene::SceneValidationFailure& failure,
    const prism::ValidationDiagnostic& diagnostic) {
  if (diagnostic.violation.rule != prism::ValidationRule::None) {
    schar reason[192]{};
    diagnostic.violation.Format(reason, sizeof(reason));
    COMET_LOG_ERROR(
        LoggerType::External, kReaderLabel, "scene validation failed",
        "asset_path", path, "entity_id", failure.entity_id, "property",
        diagnostic.GetPath().data(), "error", reason);
    return false;
  }
  COMET_LOG_ERROR(
      LoggerType::External, kReaderLabel, "scene validation failed",
      "asset_path", path, "entity_id", failure.entity_id, "error",
      failure.GetMessage());
  return false;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
