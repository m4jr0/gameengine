// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/exporter_registry.h"
////////////////////////////////////////////////////////////////////////////////

#include "exporter/model/model_exporter.h"
#include "exporter/prism/prism_exporter.h"
#include "exporter/scene/scene_exporter.h"
#include "exporter/shader/shader_exporter.h"
#include "exporter/shader/shader_module_exporter.h"
#include "exporter/texture/texture_exporter.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
template <typename... Exporters>
consteval bool HasUniqueReferenceKinds() {
  constexpr std::string_view kinds[]{Exporters::kReferenceKind...};
  for (usize i{0}; i < sizeof...(Exporters); ++i) {
    if (kinds[i].empty()) continue;
    for (usize j{0}; j < i; ++j) {
      if (kinds[i] == kinds[j]) return false;
    }
  }

  return true;
}
}  // namespace

template <typename... Exporters>
void ExporterRegistry::RegisterAll() {
  static_assert(HasUniqueReferenceKinds<Exporters...>(),
                "Duplicate asset reference kind");
  entries_.Reserve(sizeof...(Exporters));
  (entries_.PushLast(Entry{Exporters::kReferenceKind,
                           memory::UniquePtr<AssetExporter>{new Exporters{}}}),
   ...);
}

void ExporterRegistry::Initialize(
    memory::Allocator* allocator, const TString& assets,
    const TString& resources, const TString& metadata) {
  entries_ = Array<Entry>{allocator};
  RegisterAll<PrismExporter, SceneExporter, ModelExporter, ShaderExporter,
              ShaderModuleExporter, TextureExporter>();

  for (const auto& entry : entries_) {
    entry.exporter->SetRootAssetPath(assets);
    entry.exporter->SetRootResourcePath(resources);
    entry.exporter->SetRootMetadataPath(metadata);
  }
}

void ExporterRegistry::Shutdown() { entries_.Release(); }

const AssetExporter* ExporterRegistry::FindByExtension(
    CTStringView extension) const {
  for (const auto& entry : entries_) {
    if (entry.exporter->IsCompatible(extension)) return entry.exporter.get();
  }

  return nullptr;
}

const AssetExporter* ExporterRegistry::FindByKind(std::string_view kind) const {
  if (kind.empty()) return nullptr;
  for (const auto& entry : entries_) {
    if (entry.kind == kind) return entry.exporter.get();
  }

  return nullptr;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
