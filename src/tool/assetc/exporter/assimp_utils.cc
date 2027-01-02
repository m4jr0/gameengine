// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "assimp_utils.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>
#include <string>

#include "assimp/DefaultIOSystem.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/tool/assetc/asset_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
class ModelInputs final : public Assimp::DefaultIOSystem {
 public:
  ModelInputs(const TString& root, ResourceFilesContext* model)
      : root_{root}, model_{model} {}

  Assimp::IOStream* Open(const char* file, const char* mode) override {
    namespace fs = std::filesystem;
    const fs::path path{file};
    auto canonical{GetCanonicalPath(path.c_str())};
    if (canonical.IsEmpty() || !IsPathWithin(canonical, root_)) return nullptr;

    // Assimp also probes optional files. Only track successful opens and
    // skip the model itself, whose stamp is already recorded by the cook.
    Clean(canonical);
    auto* stream{DefaultIOSystem::Open(file, mode)};
    if (!stream || !model_ || canonical == model_->asset_descr.asset_abs_path) {
      return stream;
    }

    const auto relative{
        path.lexically_normal().lexically_relative(root_.GetCTStr())};
    const auto utf8{relative.generic_u8string()};
    if (model_->TrackDependency(std::string{utf8.begin(), utf8.end()})
            .IsEmpty()) {
      Close(stream);
      return nullptr;
    }
    return stream;
  }

 private:
  const TString& root_;
  ResourceFilesContext* model_;
};
}  // namespace

void ConfigureModelInputs(
    Assimp::Importer& importer, const TString& root,
    ResourceFilesContext* model) {
  // Assimp takes ownership and deletes the handler with the importer.
  importer.SetIOHandler(new ModelInputs{root, model});
}

math::Vec3 ToVec3(const aiVector3D& assimp_vec) {
  return math::Vec3{assimp_vec.x, assimp_vec.y, assimp_vec.z};
}

math::Quat ToQuat(const aiQuaternion& assimp_quat) {
  return math::Quat{assimp_quat.w, assimp_quat.x, assimp_quat.y, assimp_quat.z};
}

math::Mat4x4 ToMat4x4(const aiMatrix4x4& assimp_mat) {
  math::Mat4x4 mat{};
  mat[0][0] = assimp_mat.a1;
  mat[1][0] = assimp_mat.a2;
  mat[2][0] = assimp_mat.a3;
  mat[3][0] = assimp_mat.a4;
  mat[0][1] = assimp_mat.b1;
  mat[1][1] = assimp_mat.b2;
  mat[2][1] = assimp_mat.b3;
  mat[3][1] = assimp_mat.b4;
  mat[0][2] = assimp_mat.c1;
  mat[1][2] = assimp_mat.c2;
  mat[2][2] = assimp_mat.c3;
  mat[3][2] = assimp_mat.c4;
  mat[0][3] = assimp_mat.d1;
  mat[1][3] = assimp_mat.d2;
  mat[2][3] = assimp_mat.d3;
  mat[3][3] = assimp_mat.d4;
  return mat;
}

aiMatrix4x4 GenerateGlobalTransform(const aiNode* node) {
  auto transform{node->mTransformation};
  const auto* current{node->mParent};

  while (current != nullptr) {
    transform = current->mTransformation * transform;
    current = current->mParent;
  }

  return transform;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
