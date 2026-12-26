// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_COMPONENTS_H_
#define COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_COMPONENTS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <map>
#include <string>
#include <vector>
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/data/resource/scene/scene_resource.h"
#include "prism/schema/registry.h"

namespace comet {
namespace tool {
namespace assetc {
// Tool-only state for a single expanded scene or prefab.
class SceneComponents {
 public:
  [[nodiscard]] bool Load(
      const TString& root, const nlohmann::json& paths,
      memory::Allocator* allocator, nlohmann::json& metadata);
  [[nodiscard]] bool Read(
      scene::SceneEntityId owner, const std::string& name,
      const nlohmann::json& value, std::string& error);
  void Cook(resource::SceneResource& scene, memory::Allocator* allocator);

 private:
  struct Row {
    scene::SceneEntityId owner{scene::kInvalidSceneEntityId};
    std::vector<u8> bytes{};
    u32 index{resource::kSceneRootIndex};
  };

  prism::schema::Registry registry_{};
  std::map<std::string, std::vector<Row>> tables_{};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_SCENE_SCENE_COMPONENTS_H_
