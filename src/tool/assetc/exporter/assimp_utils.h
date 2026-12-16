// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_EXPORTER_ASSIMP_UTILS_H_
#define COMET_TOOL_ASSETC_EXPORTER_ASSIMP_UTILS_H_

// External. ///////////////////////////////////////////////////////////////////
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
// Use the same import settings for model cooking and scene subasset validation.
inline constexpr unsigned kModelImportFlags{
    aiProcess_Triangulate | aiProcess_JoinIdenticalVertices |
    aiProcess_ImproveCacheLocality | aiProcess_LimitBoneWeights |
    aiProcess_FindInvalidData | aiProcess_GenSmoothNormals |
    aiProcess_CalcTangentSpace | aiProcess_FlipUVs};

math::Vec3 ToVec3(const aiVector3D& assimp_vec);
math::Quat ToQuat(const aiQuaternion& assimp_quat);
math::Mat4x4 ToMat4x4(const aiMatrix4x4& assimp_mat);

aiMatrix4x4 GenerateGlobalTransform(const aiNode* node);
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_EXPORTER_ASSIMP_UTILS_H_
