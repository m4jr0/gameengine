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
#include <filesystem>
#include <set>
#include <utility>

#include "assimp/Importer.hpp"
#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "asset_utils.h"
#include "comet/data/asset/asset_ref.h"
#include "comet/tool/assetc/asset_exporter.h"
#include "exporter/assimp_utils.h"
#include "exporter/model/mesh_identity.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
// The scene and model exporters run independently, so validate against the
// source instead of depending on the order in which cooked files are written.
struct MeshCatalog {
  Map<u32, geometry::MeshType> meshes{};
  resource::SkeletalModelResourceId rig{};
  std::set<resource::RawResourceId> clips{};
};

using ModelRef = AssetRef<asset::Model>;
using Catalogs = Map<resource::StaticModelResourceId, MeshCatalog>;

resource::StaticModelResourceId ModelKey(const ModelRef& model) {
  return resource::GenerateResourceIdFromPath<resource::StaticModelResource>(
      model.path);
}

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
    const TString& root, CTStringView path, CTStringView metadata_path,
    memory::Allocator* allocator, MeshCatalog& catalog, CTStringView asset_path,
    bool needs_skeleton) {
  struct Params {
    CTStringView path;
    Assimp::Importer importer{};
    const aiScene* scene{nullptr};
  } params{path};
  ConfigureModelInputs(params.importer, root);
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
  if (UsesSkeletalModel(*scene)) {
    catalog.rig = resource::GenerateResourceIdFromPath<
        resource::SkeletalModelResource>(asset_path);
  }
  if (needs_skeleton) {
    if (!catalog.rig || !ValidateInverseBinds(*scene, allocator)) return false;
    CollectUniqueClips(*scene, asset_path, catalog.clips);
  }

  // Braced construction would wrap the JSON object in an array.
  auto metadata = GetMetadata(metadata_path);
  Array<u32> ids{allocator};
  if (!ResolveMeshIds(*scene, metadata, ids)) return false;
  catalog.meshes = Map<u32, geometry::MeshType>{allocator};
  Array<const aiNode*> stack{allocator};
  stack.PushLast(scene->mRootNode);
  while (!stack.IsEmpty()) {
    const auto* node{stack.TakeLast()};
    for (u32 i{0}; i < node->mNumMeshes; ++i) {
      const auto index{node->mMeshes[i]};
      if (index >= ids.GetSize()) return false;
      catalog.meshes.Set(ids[index], scene->mMeshes[index]->HasBones()
                                        ? geometry::MeshType::Skinned
                                        : geometry::MeshType::Static);
    }
    for (u32 i{0}; i < node->mNumChildren; ++i)
      stack.PushLast(node->mChildren[i]);
  }
  return true;
}

bool HasMesh(const MeshCatalog* catalog, u32 id, geometry::MeshType type) {
  if (!catalog) return false;
  const auto* actual{catalog->meshes.TryGet(id)};
  return actual && *actual == type;
}

bool ValidateRigReferences(
    const scene::SceneDocument& document, const Catalogs& catalogs,
    memory::Allocator* allocator) {
  for (const auto& entry : document.skinned_meshes) {
    if (!HasMesh(catalogs.TryGet(ModelKey(entry.data.asset_path)),
                 entry.data.mesh_id, geometry::MeshType::Skinned)) {
      return false;
    }
  }
  for (const auto& entry : document.animations) {
    const auto* catalog{catalogs.TryGet(ModelKey(entry.data.asset_path))};
    const auto clip{animation::GenerateQualifiedAnimationClipId(
        entry.data.asset_path.path, entry.data.clip, allocator)};
    if (!catalog || !catalog->clips.contains(resource::GetRaw(clip))) return false;
  }
  return true;
}
}  // namespace

bool ResolveSceneModels(
    ResourceFilesContext& context, const TString& root,
    const TString& metadata_root, const scene::SceneDocument& document,
    resource::SceneResource& cooked) {
  Catalogs catalogs{context.allocator};
  const auto load{[&](const ModelRef& model, bool needs_skeleton) {
    const auto key{ModelKey(model)};
    if (catalogs.TryGet(key)) return true;

    // Mesh and rig checks inspect the source and its persistent mesh IDs.
    // A whole-model reference that only stores the path skips this step.
    const auto& path{model.path};
    const auto utf8{std::filesystem::path{path.GetCTStr()}.generic_u8string()};
    const auto source{
        context.TrackDependency(std::string{utf8.begin(), utf8.end()})};
    if (source.IsEmpty()) return false;

    MeshCatalog catalog{};
    if (!LoadMeshCatalog(
            root, source, GenerateAssetMetadataFilePath(metadata_root / path),
            context.allocator, catalog, path, needs_skeleton)) {
      return false;
    }
    catalogs.Set(key, std::move(catalog));
    return true;
  }};

  // Inspect rigs first so a mixed model is imported only once, including
  // clip and inverse bind validation when the scene uses its skeleton.
  for (const auto& entry : document.skeletons) {
    if (!load(entry.data.asset_path, true)) return false;
  }
  if (!ValidateRigReferences(document, catalogs, context.allocator)) return false;
  for (const auto& entry : document.meshes) {
    if (!load(entry.data.asset_path, false)) return false;
  }

  // Cooking already sorted the rows. Resolve by model ID, never by the
  // original authoring index. A rigid attachment needs no skeleton entity.
  for (auto& row : cooked.meshes) {
    const auto* catalog{catalogs.TryGet(row.model_id)};
    if (!HasMesh(catalog, row.mesh_id, geometry::MeshType::Static)) {
      COMET_LOG_ERROR(LoggerType::External, "ResolveSceneModels",
                      "missing or non-rigid mesh", "model_id", row.model_id,
                      "mesh_id", row.mesh_id);
      return false;
    }
    if (catalog->rig) {
      row.skeletal_model_id = catalog->rig;
      row.model_id.Invalidate();
    }
  }
  return true;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
