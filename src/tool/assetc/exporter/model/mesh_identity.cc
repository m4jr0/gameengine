// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/model/mesh_identity.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/hash/hash.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/model/mesh_subasset_id.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
// Mesh names may repeat, and Assimp can suffix them with primitive indices.
using Key = std::pair<std::string, u64>;
using History = std::map<Key, std::vector<u32>>;

// Only pair a remaining mesh when exactly one old and one new entry match.
// First try unchanged geometry (including reindexed glTF primitives), then
// a stable name for an edited mesh. Retired IDs require an exact match.
template <typename T>
void MatchUnique(const History& previous, const std::set<u32>& retired,
                 const std::vector<Key>& keys, T Key::* field, Array<u32>& ids,
                 std::set<u32>& active) {
  std::map<T, u32> candidates;
  for (const auto& [key, values] : previous) {
    for (const auto id : values) {
      if (retired.contains(id) || active.contains(id)) continue;
      auto [it, inserted] = candidates.emplace(key.*field, id);
      if (!inserted) it->second = resource::kInvalidMeshSubassetId;
    }
  }
  std::map<T, usize> counts;
  for (usize i{0}; i < keys.size(); ++i)
    if (!ids[i]) ++counts[keys[i].*field];
  for (usize i{0}; i < keys.size(); ++i) {
    if (ids[i]) continue;
    const auto& value{keys[i].*field};
    if constexpr (is_same_v<T, std::string>)
      if (value.empty()) continue;
    const auto it{candidates.find(value)};
    if (it == candidates.end() || !it->second || counts[value] != 1) continue;
    ids[i] = it->second;
    active.insert(ids[i]);
  }
}

Key Identify(const aiScene& scene, const aiMesh& mesh) {
  const auto* material{scene.mMaterials[mesh.mMaterialIndex]};
  auto signature{GenerateHash64(material->GetName().C_Str())};
  const auto append = [&](const auto* values, usize count) {
    if (!values) return;
    signature = HashCombine(signature,
                            GenerateHash(reinterpret_cast<const schar*>(values),
                                         count * sizeof(*values)));
  };
  append(mesh.mVertices, mesh.mNumVertices);
  append(mesh.mNormals, mesh.mNumVertices);
  append(mesh.mTextureCoords[0], mesh.mNumVertices);
  for (u32 i{0}; i < mesh.mNumFaces; ++i)
    append(mesh.mFaces[i].mIndices, mesh.mFaces[i].mNumIndices);
  for (u32 i{0}; i < mesh.mNumBones; ++i) {
    const auto& bone{*mesh.mBones[i]};
    signature = HashCombine(signature, GenerateHash64(bone.mName.C_Str()));
    append(bone.mWeights, bone.mNumWeights);
  }
  return {mesh.mName.C_Str(), signature};
}

bool ReadHistory(const nlohmann::json& history, History& previous,
                 std::set<u32>& retired, u64& next) {
  if (!history.is_object() ||
      !history.contains("next") ||
      !history.at("next").is_number_unsigned() ||
      !history.contains("meshes") ||
      !history.at("meshes").is_array())
    return false;
  next = history.at("next").get<u64>();
  if (!next || next > resource::kReservedMeshSubassetId) return false;
  std::set<u32> used;
  for (const auto& entry : history.at("meshes")) {
    if (!entry.contains("name") ||
        !entry.at("name").is_string() ||
        !entry.contains("signature") ||
        !entry.at("signature").is_number_unsigned() ||
        !entry.contains("id") ||
        !entry.at("id").is_number_unsigned())
      return false;
    const auto id{entry.at("id").get<u64>()};
    if (!resource::IsValidMeshSubassetId(id) ||
        id >= next ||
        !used.insert(static_cast<u32>(id)).second)
      return false;
    if (entry.contains("retired")) {
      if (!entry.at("retired").is_boolean()) return false;
      if (entry.at("retired").get<bool>()) retired.insert(static_cast<u32>(id));
    }
    previous[{entry.at("name").get<std::string>(),
              entry.at("signature").get<u64>()}]
        .push_back(static_cast<u32>(id));
  }
  return true;
}
}  // namespace

bool ResolveMeshIds(const aiScene& scene, nlohmann::json& metadata,
                    Array<u32>& ids) {
  History previous;
  std::set<u32> retired;
  u64 next{1};
  if (metadata.contains(kMeshIdentityKey) &&
      !ReadHistory(metadata.at(kMeshIdentityKey), previous, retired, next))
    return false;

  // Consume indistinguishable entries in their previous order.
  for (auto& [key, candidates] : previous)
    std::reverse(candidates.begin(), candidates.end());
  std::vector<Key> keys;
  keys.reserve(scene.mNumMeshes);
  ids.Resize(scene.mNumMeshes);
  std::set<u32> active;
  for (u32 i{0}; i < scene.mNumMeshes; ++i) {
    ids[i] = 0;
    const auto& mesh{*scene.mMeshes[i]};
    if (mesh.mMaterialIndex >= scene.mNumMaterials) return false;
    const auto& key{keys.emplace_back(Identify(scene, mesh))};
    const auto it{previous.find(key)};
    if (it == previous.end() || it->second.empty()) continue;
    ids[i] = it->second.back();
    it->second.pop_back();
  }
  if (!previous.empty()) {
    MatchUnique(previous, retired, keys, &Key::second, ids, active);
    MatchUnique(previous, retired, keys, &Key::first, ids, active);
  }
  auto entries = nlohmann::json::array();
  for (u32 i{0}; i < scene.mNumMeshes; ++i) {
    const auto& [name, signature]{keys[i]};
    if (!ids[i]) {
      // New meshes never reuse a missing mesh's ID.
      if (!resource::IsValidMeshSubassetId(next)) return false;
      ids[i] = static_cast<u32>(next++);
    }
    entries.push_back(
        {{"id", ids[i]}, {"name", name}, {"signature", signature}});
  }
  // Keep removed meshes out of the catalog, but let an exact restoration
  // (for example after undoing an edit) reclaim the original ID.
  for (const auto& [key, candidates] : previous) {
    for (const auto id : candidates) {
      if (!active.contains(id))
        entries.push_back({{"id", id},
                           {"name", key.first},
                           {"signature", key.second},
                           {"retired", true}});
    }
  }
  metadata[kMeshIdentityKey] = {{"next", next}, {"meshes", std::move(entries)}};
  return true;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
