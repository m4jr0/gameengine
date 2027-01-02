// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_ASSIMP_UTILS_H_
#define COMET_TOOL_ASSETC_EXPORTER_ASSIMP_UTILS_H_

// External. ///////////////////////////////////////////////////////////////////
#include "assimp/Importer.hpp"
#include "assimp/matrix4x4.h"
#include "assimp/postprocess.h"
#include "assimp/quaternion.h"
#include "assimp/scene.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core.h"
#include "comet/core/essentials.h"

namespace comet {
namespace tool {
namespace assetc {
struct ResourceFilesContext;

// Both import paths enforce the asset root. Only the model exporter owns
// the dependencies on buffers and material libraries opened by Assimp.
void ConfigureModelInputs(
    Assimp::Importer& importer, const TString& root,
    ResourceFilesContext* model = nullptr);

// Use the same import settings for model cooking and scene subasset validation.
inline constexpr unsigned kModelImportFlags{
    aiProcess_Triangulate | aiProcess_JoinIdenticalVertices |
    aiProcess_ImproveCacheLocality | aiProcess_LimitBoneWeights |
    aiProcess_FindInvalidData | aiProcess_GenSmoothNormals |
    aiProcess_CalcTangentSpace | aiProcess_FlipUVs};

// Animated node hierarchies still need the skeletal container even if
// every mesh is rigid. A bind-pose rig needs it even without clips.
[[nodiscard]] inline bool UsesSkeletalModel(const aiScene& scene) {
  if (scene.HasAnimations()) return true;
  for (u32 i{0}; i < scene.mNumMeshes; ++i) {
    if (scene.mMeshes[i]->HasBones()) return true;
  }
  return false;
}

math::Vec3 ToVec3(const aiVector3D& assimp_vec);
math::Quat ToQuat(const aiQuaternion& assimp_quat);
math::Mat4x4 ToMat4x4(const aiMatrix4x4& assimp_mat);

aiMatrix4x4 GenerateGlobalTransform(const aiNode* node);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_ASSIMP_UTILS_H_
