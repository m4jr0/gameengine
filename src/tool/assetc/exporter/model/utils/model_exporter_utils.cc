// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "model_exporter_utils.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"
#include "exporter/assimp_utils.h"
#include "exporter/model/model_export_label.h"
#include "exporter/model/utils/animation_export_utils.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
template <typename TModelExport>
void PopulateIndexedVertices(TModelExport& model_export, const aiMesh* raw_mesh,
                             const Map<usize, ModelVertexWeights>* weights,
                             Array<geometry::SkinnedVertex>& vertices,
                             math::Vec3& min_extents, math::Vec3& max_extents) {
  COMET_ASSERT(raw_mesh != nullptr,
               "model_exporter_utils::internal::PopulateIndexedVertices",
               "raw mesh is null");

  const auto vertex_count{static_cast<usize>(raw_mesh->mNumVertices)};
  vertices = Array<geometry::SkinnedVertex>{model_export.allocator};
  vertices.Reserve(vertex_count);

  min_extents = math::Vec3{kF32Max};
  max_extents = math::Vec3{-kF32Max};

  for (usize index{0}; index < vertex_count; ++index) {
    auto& vertex{vertices.EmplaceLast()};
    PopulateVertex(raw_mesh, index, vertex);

    if (weights != nullptr) {
      PopulateVertexWeights(weights->TryGet(index), vertex);
    }

    UpdateExtents(vertex, min_extents, max_extents);
  }
}

// Assimp offsets map source mesh vertices into joint bind space. In glTF the
// skinned mesh node transform is ignored (the joints determine its placement).
// Other importers express the mesh bind space through its referencing node.
void CollectMeshBindTransforms(const aiNode* node, const math::Mat4& parent,
                               Array<math::Mat4>& transforms,
                               Array<bool>& visited) {
  const auto global{parent * ToMat4x4(node->mTransformation)};
  for (u32 i{0}; i < node->mNumMeshes; ++i) {
    const auto index{node->mMeshes[i]};
    if (!visited[index]) {
      transforms[index] = global;
      visited[index] = true;
    }
  }
  for (u32 i{0}; i < node->mNumChildren; ++i) {
    CollectMeshBindTransforms(node->mChildren[i], global, transforms, visited);
  }
}

bool AreBindMatricesEqual(const math::Mat4& a, const math::Mat4& b) {
  for (s32 col{0}; col < math::GetColumnCount(a); ++col) {
    for (s32 row{0}; row < math::GetComponentCount(a[col]); ++row) {
      const auto tolerance{.0001f *
                           math::Max(1.0f, math::Max(math::Abs(a[col][row]),
                                                     math::Abs(b[col][row])))};
      if (!(math::Abs(a[col][row] - b[col][row]) <= tolerance)) return false;
    }
  }
  return true;
}

void BakeSkinBindSpace(const math::Mat4& bind, resource::SkinnedMeshResource& mesh,
                       math::Vec3& min_extents, math::Vec3& max_extents) {
  if (bind == math::Mat4{1.0f}) return;
  const math::Mat3 linear{bind};
  const auto normal_matrix{math::GetTransposedCopy(math::GetInverse(linear))};
  const auto handedness{math::GetDeterminant(linear) < .0f ? -1.0f : 1.0f};
  min_extents = math::Vec3{kF32Max};
  max_extents = math::Vec3{-kF32Max};
  for (auto& vertex : mesh.vertices) {
    vertex.position = math::Vec3{bind * math::Vec4{vertex.position, 1.0f}};
    vertex.normal = math::GetNormalizedCopy(normal_matrix * vertex.normal);
    const auto tangent{math::GetNormalizedCopy(linear * math::Vec3{vertex.tangent})};
    vertex.tangent = math::Vec4{tangent, vertex.tangent.w * handedness};
    UpdateExtents(vertex, min_extents, max_extents);
  }
}

template <typename TModelExport>
void LoadMeshInternal(TModelExport& model_export, const aiMesh* raw_mesh) {
  auto& model{model_export.resources->model};
  auto& mesh_resource{model.meshes.EmplaceLast()};
  mesh_resource.resource_id = model.id;
  mesh_resource.type = raw_mesh->HasBones() ? geometry::MeshType::Skinned
                                            : geometry::MeshType::Static;

  math::Vec3 min_extents;
  math::Vec3 max_extents;
  PopulateVertices(model_export, raw_mesh, mesh_resource.vertices, min_extents,
                   max_extents);
  if constexpr (is_same_v<TModelExport, SkeletalModelExport>) {
    if (raw_mesh->HasBones()) {
      BakeSkinBindSpace(
          model_export.mesh_bind_transforms[model.meshes.GetSize() - 1],
          mesh_resource, min_extents, max_extents);
    }
  }
  PopulateIndices(model_export, raw_mesh, mesh_resource.indices);
  mesh_resource.local_center = (max_extents + min_extents) * .5f;
  mesh_resource.local_max_extents = max_extents - mesh_resource.local_center;
}

template <typename TModelExport>
void LoadModelNode(TModelExport& model_export, const aiNode* raw_node,
                   resource::ModelNodeIndex parent_index) {
  auto& model{model_export.resources->model};
  const auto node_index{
      static_cast<resource::ModelNodeIndex>(model.nodes.GetSize())};
  auto& node{model.nodes.EmplaceLast()};
  node.parent_index = parent_index;
  node.local = ToMat4x4(raw_node->mTransformation);
  node.name = Array<schar>::FromData(model_export.allocator,
                                    raw_node->mName.C_Str(),
                                    raw_node->mName.length);

  for (usize i{0}; i < raw_node->mNumMeshes; ++i) {
    const auto source_index{raw_node->mMeshes[i]};
    const auto* raw_mesh{model_export.scene->mMeshes[source_index]};
    const auto* material{
        model_export.scene->mMaterials[raw_mesh->mMaterialIndex]};
    model.mesh_references.PushLast(resource::ModelMeshReference{
        node_index, source_index,
        resource::GenerateQualifiedMaterialId(model_export.path,
            material->GetName().C_Str(), raw_mesh->mMaterialIndex)});
  }

  for (usize i{0}; i < raw_node->mNumChildren; ++i) {
    LoadModelNode(model_export, raw_node->mChildren[i], node_index);
  }
}

template <typename TModelExport>
void LoadModelHierarchy(TModelExport& model_export) {
  auto& model{model_export.resources->model};
  model.nodes = Array<resource::ModelNode>{model_export.allocator};
  model.mesh_references =
      Array<resource::ModelMeshReference>{model_export.allocator};
  // References use dense source indices. The exporter assigns persistent
  // subasset IDs separately, after processing the hierarchy.
  model.meshes.Reserve(model_export.scene->mNumMeshes);
  for (u32 i{0}; i < model_export.scene->mNumMeshes; ++i) {
    LoadMeshInternal(model_export, model_export.scene->mMeshes[i]);
  }
  LoadModelNode(model_export, model_export.scene->mRootNode,
                resource::kInvalidModelNodeIndex);
}
}  // namespace

void RegisterJoint(SkeletalModelExport& model_export, const aiNode* node,
                   geometry::SkeletonJointIndex parent_index) {
  const auto* scene{model_export.scene};
  const auto* node_name{node->mName.C_Str()};
  bool has_offset{false};
  math::Mat4 inverse_bind{1.0f};

  for (u32 i{0}; i < scene->mNumMeshes; ++i) {
    const auto* mesh{scene->mMeshes[i]};

    for (u32 j{0}; j < mesh->mNumBones; ++j) {
      const auto* bone{mesh->mBones[j]};
      if (!AreStringsEqual(bone->mName.C_Str(), node_name)) continue;

      // If v_model = B * v_source, the model-space inverse bind is O * B^-1.
      const auto candidate{
          ToMat4x4(bone->mOffsetMatrix) *
          math::GetInverse(model_export.mesh_bind_transforms[i])};
      if (has_offset && !AreBindMatricesEqual(inverse_bind, candidate)) {
        COMET_LOG_ERROR(LoggerType::External,
                        "model_exporter_utils::RegisterJoint",
                        "incompatible inverse binds for shared skeleton joint",
                        "joint", node_name, "asset_path", model_export.path);
        model_export.is_valid = false;
      } else {
        inverse_bind = candidate;
        has_offset = true;
      }
    }
  }

  auto& joints{model_export.resources->skeleton.skeleton.joints};
  geometry::SkeletonJointIndex joint_index{
      static_cast<geometry::SkeletonJointIndex>(joints.GetSize())};
  auto& joint{joints.EmplaceLast()};
  model_export.skeleton_joint_map.Set(node_name, joint_index);
  joint.id = GenerateSkeletonJointId(node);
  joint.parent_index = parent_index;

  if (has_offset) {
    joint.bind_pose_inv = inverse_bind;
  } else {
    const auto global_bind_transform{GenerateGlobalTransform(node)};
    joint.bind_pose_inv = math::GetInverse(ToMat4x4(global_bind_transform));
  }

  for (u32 i{0}; i < node->mNumChildren; ++i) {
    RegisterJoint(model_export, node->mChildren[i], joint_index);
  }
}

void PopulateSkeletonJoints(SkeletalModelExport& model_export) {
  model_export.skeleton_joint_map =
      Map<const schar*, geometry::SkeletonJointIndex>::WithCapacity(
          model_export.allocator, 256);

  RegisterJoint(model_export, model_export.scene->mRootNode,
                geometry::kInvalidSkeletonJointIndex);
}

void PopulateVertices(StaticModelExport& model_export, const aiMesh* raw_mesh,
                      Array<geometry::SkinnedVertex>& vertices,
                      math::Vec3& min_extents, math::Vec3& max_extents) {
  PopulateIndexedVertices(model_export, raw_mesh, nullptr, vertices,
                          min_extents, max_extents);
}

void PopulateVertices(SkeletalModelExport& model_export, const aiMesh* raw_mesh,
                      Array<geometry::SkinnedVertex>& vertices,
                      math::Vec3& min_extents, math::Vec3& max_extents) {
  if (!raw_mesh->HasBones()) {
    PopulateIndexedVertices(model_export, raw_mesh, nullptr, vertices,
                            min_extents, max_extents);
    return;
  }
  const auto weights{GenerateMeshWeights(model_export, raw_mesh)};
  PopulateIndexedVertices(model_export, raw_mesh, &weights, vertices,
                          min_extents, max_extents);
}

void PopulateIndices(ModelExport& model_export, const aiMesh* raw_mesh,
                     Array<geometry::Index>& indices) {
  COMET_ASSERT(raw_mesh != nullptr, "model_exporter_utils::PopulateIndices",
               "raw mesh is null");

  indices = Array<geometry::Index>{model_export.allocator};
  indices.Reserve(static_cast<usize>(raw_mesh->mNumFaces * 3));

  for (usize face_index{0}; face_index < raw_mesh->mNumFaces; ++face_index) {
    const auto& face{raw_mesh->mFaces[face_index]};
    COMET_ASSERT(face.mNumIndices == 3, "model_exporter_utils::PopulateIndices",
                 "mesh is not triangulated", "face_index", face_index,
                 "index_count", face.mNumIndices);

    for (usize corner_index{0}; corner_index < face.mNumIndices;
         ++corner_index) {
      indices.PushLast(face.mIndices[corner_index]);
    }
  }
}

void PopulateVertexWeights(const ModelVertexWeights* weights,
                           geometry::SkinnedVertex& vertex) {
  if (weights == nullptr) {
    return;
  }

  for (geometry::SkeletonJointIndex i{0}; i < weights->weight_count; ++i) {
    vertex.joint_indices[i] = weights->joint_indices[i];
    vertex.joint_weights[i] = weights->weights[i];
  }

  NormalizeVertexWeights(vertex);
}

void NormalizeVertexWeights(geometry::SkinnedVertex& vertex) {
  auto weight_sum{.0f};

  for (u32 i{0}; i < geometry::kMaxSkeletonJointCount; ++i) {
    weight_sum += vertex.joint_weights[i];
  }

  if (weight_sum == .0f) {
    return;
  }

  for (u32 i{0}; i < geometry::kMaxSkeletonJointCount; ++i) {
    vertex.joint_weights[i] /= weight_sum;
  }
}

Map<usize, ModelVertexWeights> GenerateMeshWeights(
    SkeletalModelExport& model_export, const aiMesh* raw_mesh) {
  auto& skeleton_joint_map{model_export.skeleton_joint_map};
  const auto vertex_count{raw_mesh->mNumVertices};

  auto weights{Map<usize, ModelVertexWeights>::WithCapacity(
      model_export.allocator, vertex_count * geometry::kMaxSkeletonJointCount)};

  for (u32 i{0}; i < raw_mesh->mNumBones; ++i) {
    const auto* raw_bone{raw_mesh->mBones[i]};
    const auto* joint_index_ptr{
        skeleton_joint_map.TryGet(raw_bone->mName.C_Str())};

    if (joint_index_ptr == nullptr) {
      COMET_LOG_WARNING(
          LoggerType::External, "model_exporter_utils::GenerateMeshWeights",
          "bone has no corresponding skeleton node", "bone",
          raw_bone->mName.C_Str(), "asset_path", model_export.path);
      continue;
    }
    const auto joint_index{*joint_index_ptr};

    for (u32 j{0}; j < raw_bone->mNumWeights; ++j) {
      const auto& weight{raw_bone->mWeights[j]};
      auto* weight_data{weights.TryGet(weight.mVertexId)};

      if (weight_data == nullptr) {
        weight_data = &weights.Emplace(weight.mVertexId).value;
      }

      if (weight_data->weight_count >= geometry::kMaxSkeletonJointCount) {
        COMET_LOG_WARNING(
            LoggerType::External, "model_exporter_utils::GenerateMeshWeights",
            "vertex has too many bone weights, discarding excess", "vertex_id",
            weight.mVertexId, "max_weight_count",
            geometry::kMaxSkeletonJointCount, "asset_path", model_export.path);
        continue;
      }

      weight_data->joint_indices[weight_data->weight_count] = joint_index;
      weight_data->weights[weight_data->weight_count] = weight.mWeight;
      ++weight_data->weight_count;
    }
  }

  return weights;
}

StaticModelResources LoadStaticModel(memory::Allocator* allocator,
                                     const aiScene* scene, CTStringView path) {
  StaticModelResources resources{};

  StaticModelExport model_export{};
  model_export.type = ModelExportType::Static;
  model_export.allocator = allocator;
  model_export.scene = scene;
  model_export.path = path.GetCTStr();
  model_export.resources = &resources;

  resources.model.id =
      resource::GenerateResourceIdFromPath<resource::StaticModelResource>(path)
          .GetValue();

  resources.model.type_id = resource::StaticModelResource::kResourceTypeId;
  resources.model.meshes = Array<resource::StaticMeshResource>{allocator};

  LoadModelHierarchy(model_export);
  return resources;
}

SkeletalModelResources LoadSkeletalModel(memory::Allocator* allocator,
                                         const aiScene* scene,
                                         CTStringView path) {
  COMET_ASSERT(allocator != nullptr, "model_exporter_utils::LoadSkeletalModel",
               "allocator is null");
  COMET_ASSERT(scene != nullptr, "model_exporter_utils::LoadSkeletalModel",
               "scene is null");

  SkeletalModelResources resources{};

  resources.skeleton.id =
      resource::GenerateResourceIdFromPath<resource::SkeletonResource>(path)
          .GetValue();

  resources.skeleton.type_id = resource::SkeletonResource::kResourceTypeId;
  resources.skeleton.skeleton.id = resources.skeleton.id;
  resources.skeleton.skeleton.joints =
      Array<geometry::SkeletonJoint>{allocator};

  SkeletalModelExport model_export{};
  model_export.type = ModelExportType::Skeletal;
  model_export.allocator = allocator;
  model_export.scene = scene;
  model_export.path = path.GetCTStr();
  model_export.resources = &resources;

  model_export.mesh_bind_transforms = Array<math::Mat4>{allocator};
  model_export.mesh_bind_transforms.Resize(scene->mNumMeshes);
  for (auto& bind : model_export.mesh_bind_transforms) bind = math::Mat4{1.0f};
  Array<bool> visited{allocator};
  visited.Resize(scene->mNumMeshes);
  CollectMeshBindTransforms(scene->mRootNode, math::Mat4{1.0f},
                            model_export.mesh_bind_transforms, visited);

  const auto extension{GetExtension(path)};
  const auto is_gltf{extension == COMET_TCHAR("gltf") ||
                     extension == COMET_TCHAR("glb")};
  for (u32 i{0}; i < scene->mNumMeshes; ++i) {
    if (!scene->mMeshes[i]->HasBones()) continue;
    auto& bind{model_export.mesh_bind_transforms[i]};
    const auto determinant{math::GetDeterminant(bind)};
    if (!math::IsFinite(determinant) || determinant == .0f) {
      COMET_LOG_ERROR(LoggerType::External,
                      "model_exporter_utils::LoadSkeletalModel",
                      "singular mesh bind transform", "asset_path",
                      model_export.path);
      return {};
    }
    if (is_gltf) bind = math::Mat4{1.0f};
  }

  PopulateSkeletonJoints(model_export);
  if (!model_export.is_valid) return {};

  resources.model.id =
      resource::GenerateResourceIdFromPath<resource::SkeletalModelResource>(
          path)
          .GetValue();

  resources.model.type_id = resource::SkeletalModelResource::kResourceTypeId;
  resources.model.skeleton_id = resources.skeleton.skeleton.id;
  resources.model.meshes = Array<resource::SkinnedMeshResource>{allocator};

  LoadModelHierarchy(model_export);

  resources.animation_clips =
      LoadAnimationClips(model_export, resources.skeleton.skeleton);

  return resources;
}

void InitializeDefaultTextureMap(resource::TextureMapResource& map,
                                 render::TextureType type) {
  map.texture_resource_id.Invalidate();
  map.type = type;
  map.u_repeat_mode = render::TextureRepeatMode::Repeat;
  map.v_repeat_mode = render::TextureRepeatMode::Repeat;
  map.w_repeat_mode = render::TextureRepeatMode::Repeat;
  map.min_filter_mode = render::TextureFilterMode::Linear;
  map.mag_filter_mode = render::TextureFilterMode::Linear;
}

render::TextureType GetTextureType(aiTextureType raw_texture_type) {
  switch (raw_texture_type) {
    case aiTextureType_BASE_COLOR:
    case aiTextureType_DIFFUSE:
      return render::TextureType::Diffuse;

    case aiTextureType_SPECULAR:
      return render::TextureType::Specular;

    case aiTextureType_NORMALS:
    case aiTextureType_HEIGHT:
      return render::TextureType::Normal;

    case aiTextureType_AMBIENT:
      return render::TextureType::Ambient;

    default:
      return render::TextureType::Unknown;
  }
}

render::TextureRepeatMode GetTextureRepeatMode(
    aiTextureMapMode raw_texture_repeat_mode) {
  switch (raw_texture_repeat_mode) {
    case aiTextureMapMode_Wrap:
      return render::TextureRepeatMode::Repeat;
    case aiTextureMapMode_Mirror:
      return render::TextureRepeatMode::MirroredRepeat;
    case aiTextureMapMode_Clamp:
      return render::TextureRepeatMode::ClampToEdge;
    case aiTextureMapMode_Decal:
      return render::TextureRepeatMode::ClampToBorder;
    default:
      return render::TextureRepeatMode::Unknown;
  }
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
