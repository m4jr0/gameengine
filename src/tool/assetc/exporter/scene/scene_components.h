// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_COMPONENTS_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_COMPONENTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/reflection/reflection.h"
#include "comet/data/resource/scene/scene_resource.h"
#include "comet/data/scene/scene_document.h"
#include "exporter/prism/prism_references.h"
#include "prism/schema/value.h"
#include "prism/semantic/metadata.h"

namespace comet {
namespace tool {
namespace assetc {
inline constexpr schar kSceneComponentKey[]{"scene.component"};

template <typename T>
[[nodiscard]] consteval const schar* GetBuiltInComponentName() {
  constexpr auto* name{
      reflection::ReflectionTraits<T>::FindMetadata(kSceneComponentKey)};
  static_assert(name != nullptr, "Missing scene.component metadata");
  static_assert(
      prism::Metadata::IsValidKey(name),
      "Invalid built-in scene component name");
  static_assert(
      resource::ResourceTypeName{name}.starts_with(
          resource::kBuiltInComponentPrefix),
      "Built-in component names must use the reserved prefix");
  return name;
}

// Tool-only state for a single expanded scene or prefab.
class SceneComponents {
 public:
  [[nodiscard]] bool Load(
      const ExporterRegistry& exporters, const TString& root,
      const nlohmann::json& paths,
      memory::Allocator* allocator, nlohmann::json& metadata);
  [[nodiscard]] bool Read(
      scene::SceneEntityId owner, const std::string& name,
      nlohmann::json& value, AssetReferences* inputs, std::string& error);
  [[nodiscard]] bool Remap(
      nlohmann::json& components, const EntityReferenceVisitor& remap) const;
  [[nodiscard]] bool ValidateReferences(const scene::SceneDocument& document);
  void Cook(resource::SceneResource& scene, memory::Allocator* allocator);

 private:
  struct Row {
    scene::SceneEntityId owner{scene::kInvalidSceneEntityId};
    std::vector<u8> bytes{};
    u32 index{resource::kSceneRootIndex};
  };

  [[nodiscard]] bool RegisterComponents(std::string& error);

  bool has_entity_ids_{false};
  std::set<std::pair<u64, u64>> references_{};
  const prism::schema::ValueCodec* codec_{nullptr};
  prism::schema::Registry registry_{};
  ReferenceSchema reference_schema_{};
  // Authored keys can differ from the stable type names stored in the scene.
  std::map<std::string, const prism::schema::Type*> components_{};
  std::map<std::string, std::vector<Row>> tables_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_COMPONENTS_H_
