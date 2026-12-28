// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/scene/scene_model_validation.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cmath>
#include <set>
#include <utility>

#include "assimp/Importer.hpp"
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset_utils.h"
#include "exporter/asset_exporter.h"
#include "exporter/assimp_utils.h"
#include "exporter/model/mesh_identity.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
// The scene and model exporters run independently, so validate against the
// source instead of depending on the order in which cooked files are written.
using MeshCatalog = Map<u32, bool>;

bool ValidateInverseBinds(const aiScene& scene, memory::Allocator* allocator) {
  constexpr f32 kBindTolerance{0.0001f};
  // All authored meshes sharing a palette must agree on inverse bind
  // matrices for shared joints. The legacy format has one bind per joint.
  Map<stringid::StringId, math::Mat4> inverse_binds{allocator};
  for (u32 i{0}; i < scene.mNumMeshes; ++i) {
    const auto* mesh{scene.mMeshes[i]};
    for (u32 j{0}; j < mesh->mNumBones; ++j) {
      const auto* bone{mesh->mBones[j]};
      const auto id{COMET_STRING_ID(bone->mName.C_Str())};
      const auto inverse{ToMat4x4(bone->mOffsetMatrix)};
      const auto* previous{inverse_binds.TryGet(id)};
      if (previous == nullptr) {
        inverse_binds.Set(id, inverse);
        continue;
      }
      for (u32 column{0}; column < 4; ++column)
        for (u32 row{0}; row < 4; ++row)
          if (std::abs((*previous)[column][row] - inverse[column][row]) >
              kBindTolerance)
            return false;
    }
  }
  return true;
}

void CollectUniqueClips(
    const aiScene& scene, CTStringView asset_path,
    std::set<resource::RawResourceId>& clips) {
  std::set<resource::RawResourceId> ambiguous{};
  for (u32 i{0}; i < scene.mNumAnimations; ++i) {
    const auto id{resource::GetRaw(
        animation::GenerateQualifiedAnimationClipId(
            asset_path, scene.mAnimations[i]->mName.C_Str()))};
    if (!clips.insert(id).second) ambiguous.insert(id);
  }
  for (const auto id : ambiguous) clips.erase(id);
}

bool LoadMeshCatalog(
    CTStringView path, CTStringView metadata_path, memory::Allocator* allocator,
    MeshCatalog& catalog, std::set<resource::RawResourceId>* clips = nullptr,
    CTStringView asset_path = {}) {
  struct Params {
    CTStringView path;
    Assimp::Importer importer{};
    const aiScene* scene{nullptr};
  } params{path};
  job::CounterGuard guard{};
  job::Scheduler::Get().KickAndWait(
      job::GenerateIOJobDescr(
          [](job::IOJobParamsHandle handle) {
            auto& params{*static_cast<Params*>(handle)};
            const NarrowPathBuffer narrow_path{params.path};
            if (narrow_path.GetData() != nullptr) {
              params.scene = params.importer.ReadFile(
                  narrow_path.GetData(), kModelImportFlags);
            }
          },
          &params, guard.GetCounter()));

  const auto* scene{params.scene};
  if (scene == nullptr ||
      scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE ||
      scene->mRootNode == nullptr)
    return false;
  // Do not author skinned geometry through the static mesh path, even if a
  // source has bones but no animation clips.
  bool has_bones{false};
  for (u32 i{0}; i < scene->mNumMeshes; ++i)
    has_bones |= scene->mMeshes[i]->HasBones();
  if (clips == nullptr ? (has_bones || scene->HasAnimations()) : !has_bones)
    return false;
  if (clips != nullptr) {
    if (!ValidateInverseBinds(*scene, allocator)) return false;
    CollectUniqueClips(*scene, asset_path, *clips);
  }

  // Braced construction would wrap the JSON object in an array.
  auto metadata = GetMetadata(metadata_path);
  Array<u32> ids{allocator};
  if (!ResolveMeshIds(*scene, metadata, ids)) return false;
  catalog = MeshCatalog{allocator};
  Array<const aiNode*> stack{allocator};
  stack.PushLast(scene->mRootNode);
  while (!stack.IsEmpty()) {
    const auto* node{stack.TakeLast()};
    for (u32 i{0}; i < node->mNumMeshes; ++i) {
      const auto index{node->mMeshes[i]};
      if (index >= ids.GetSize()) return false;
      if (!clips || scene->mMeshes[index]->HasBones())
        catalog.Set(ids[index], true);
    }
    for (u32 i{0}; i < node->mNumChildren; ++i)
      stack.PushLast(node->mChildren[i]);
  }
  return true;
}

struct ModelInputs {
  const TString& root;
  const TString& metadata_root;
  memory::Allocator* allocator;

  [[nodiscard]] bool Load(
      const TString& path, MeshCatalog& meshes,
      std::set<resource::RawResourceId>* clips = nullptr) const {
    return LoadMeshCatalog(
        root / path, GenerateAssetMetadataFilePath(metadata_root / path),
        allocator, meshes, clips, path);
  }
};

bool ValidateStaticMeshes(
    const scene::SceneDocument& document, const ModelInputs& inputs) {
  Map<resource::StaticModelResourceId, MeshCatalog> catalogs{inputs.allocator};
  for (const auto& entry : document.meshes) {
    const auto& mesh{entry.data};
    const auto id{
        resource::GenerateResourceIdFromPath<resource::StaticModelResource>(
            mesh.asset_path)};
    const auto* catalog{catalogs.TryGet(id)};
    if (!catalog) {
      MeshCatalog loaded{inputs.allocator};
      if (!inputs.Load(mesh.asset_path, loaded)) return false;
      catalogs.Set(id, std::move(loaded));
      catalog = catalogs.TryGet(id);
    }
    if (!catalog || !catalog->TryGet(mesh.mesh_id)) {
      COMET_LOG_ERROR(
          LoggerType::External, "SceneExporter::ValidateStaticMeshes",
          "missing or unsupported static mesh subasset", "model_path",
          mesh.asset_path, "mesh_id", mesh.mesh_id);
      return false;
    }
  }
  return true;
}

bool ValidateRigReferences(
    const scene::SceneDocument& document, const ModelInputs& inputs) {
  struct SkinCatalog {
    MeshCatalog meshes{};
    std::set<resource::RawResourceId> clips{};
  };
  Map<resource::SkeletonResourceId, SkinCatalog> catalogs{inputs.allocator};
  const auto skeleton_id{[](const TString& path) {
    return resource::GenerateResourceIdFromPath<resource::SkeletonResource>(
        path);
  }};

  for (const auto& entry : document.skeletons) {
    const auto& path{entry.data.asset_path};
    const auto id{skeleton_id(path)};
    if (catalogs.TryGet(id)) continue;
    SkinCatalog catalog{};
    if (!inputs.Load(path, catalog.meshes, &catalog.clips)) return false;
    catalogs.Set(id, std::move(catalog));
  }
  for (const auto& entry : document.skinned_meshes) {
    const auto* catalog{catalogs.TryGet(skeleton_id(entry.data.asset_path))};
    if (!catalog || !catalog->meshes.TryGet(entry.data.mesh_id)) return false;
  }
  for (const auto& entry : document.animations) {
    const auto* catalog{catalogs.TryGet(skeleton_id(entry.data.asset_path))};
    if (!catalog) return false;
    const auto clip{animation::GenerateQualifiedAnimationClipId(
        entry.data.asset_path, entry.data.clip, inputs.allocator)};
    if (!catalog->clips.contains(resource::GetRaw(clip))) return false;
  }
  return true;
}

bool TrackModelInputs(
    AssetDescr& asset, const TString& root,
    const std::set<std::string>& paths) {
  // Check each unique source before opening any model catalogs. This also
  // covers whole-model entries which do not need a mesh lookup.
  auto& models{asset.metadata[kCometEditorAssetMetadataKeySceneMeshAssets]};
  models = nlohmann::json::object();
  for (const auto& path : paths) {
    const auto file{TrackAssetInput(root, path, models)};
    if (file.IsEmpty() || !IsModelAssetExtension(GetExtension(file))) {
      COMET_LOG_ERROR(
          LoggerType::External, "SceneExporter::TrackModelInputs",
          "missing or unsupported model asset", "model_path", path.c_str());
      return false;
    }
  }
  return true;
}
}  // namespace

bool ValidateSceneModels(
    ResourceFilesContext& context, const TString& root,
    const TString& metadata_root, const scene::SceneDocument& document,
    const std::set<std::string>& paths) {
  if (!TrackModelInputs(context.asset_descr, root, paths)) return false;
  const ModelInputs inputs{root, metadata_root, context.allocator};
  if (!ValidateStaticMeshes(document, inputs)) return false;
  return ValidateRigReferences(document, inputs);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
