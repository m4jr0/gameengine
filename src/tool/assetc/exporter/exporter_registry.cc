// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "exporter/exporter_registry.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "comet/core/algorithm/search.h"
#include "comet/core/algorithm/sort.h"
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
using internal::ExporterRegistration;

constexpr bool SameExtension(CTStringView a, CTStringView b) {
  if (a.GetLength() != b.GetLength()) return false;
  for (usize i{0}; i < a.GetLength(); ++i) {
    if (a[i] != b[i]) return false;
  }
  return true;
}

// GetExtension returns the last suffix without its dot, in lowercase.
// Metadata files are consumed by the processor before exporter dispatch.
constexpr bool IsValidExtension(CTStringView extension) {
  if (extension.IsEmpty() || !extension.GetCTStr()) return false;
  for (usize i{0}; i < extension.GetLength(); ++i) {
    const auto c{extension[i]};
    if (c <= ' ' ||
        c == '.' ||
        c == '/' ||
        c == '\\' ||
        c == ':' ||
        (c >= 'A' && c <= 'Z')) {
      return false;
    }
  }
  return !SameExtension(extension, kCometEditorAssetMetadataFileExtension);
}

constexpr bool ClaimsExtension(
    std::span<const CTStringView> extensions, CTStringView candidate) {
  for (const auto extension : extensions) {
    if (SameExtension(extension, candidate)) return true;
  }
  return false;
}

constexpr const char* RegistrationError(
    const ExporterRegistration& entry,
    std::span<const ExporterRegistration> previous) {
  if (entry.extensions.empty()) return "missing exporter extensions";
  if (entry.kind.find('\0') != std::string_view::npos) {
    return "invalid exporter kind";
  }
  for (const auto& prior : previous) {
    if (!entry.kind.empty() && entry.kind == prior.kind) {
      return "duplicate exporter kind";
    }
  }

  for (usize i{0}; i < entry.extensions.size(); ++i) {
    const auto extension{entry.extensions[i]};
    if (!IsValidExtension(extension)) return "invalid exporter extension";
    if (ClaimsExtension(entry.extensions.first(i), extension)) {
      return "duplicate exporter extension";
    }
    for (const auto& prior : previous) {
      if (ClaimsExtension(prior.extensions, extension)) {
        return "ambiguous exporter extension";
      }
    }
  }
  return nullptr;
}

consteval bool ValidBuiltins(std::span<const ExporterRegistration> entries) {
  for (usize i{0}; i < entries.size(); ++i) {
    if (RegistrationError(entries[i], entries.first(i))) return false;
  }
  return true;
}

template <typename Entry, typename Key>
const AssetExporter* FindOwner(const Array<Entry>& entries, Key key) {
  const auto index{LowerBoundIndex(
      entries, key,
      [](const Entry& entry, Key value) { return entry.name < value; })};
  if (index == entries.GetSize() || entries[index].name != key) return nullptr;
  return entries[index].owner;
}
}  // namespace

void Compiler::RegisterBuiltins() {
  if (!registrations_.IsEmpty()) return;

  static constexpr ExporterRegistration kBuiltins[]{
      Describe<PrismExporter>(),        Describe<SceneExporter>(),
      Describe<ModelExporter>(),        Describe<ShaderExporter>(),
      Describe<ShaderModuleExporter>(), Describe<TextureExporter>()};
  static_assert(
      ValidBuiltins(kBuiltins), "Invalid built-in exporter registration");
  registrations_.Reserve(std::size(kBuiltins));
  for (const auto& entry : kBuiltins) registrations_.PushLast(entry);
}

bool Compiler::AddExporter(const ExporterRegistration& entry) {
  const std::span<const ExporterRegistration> previous{
      registrations_.GetData(), registrations_.GetSize()};
  if (const auto* error{RegistrationError(entry, previous)}) {
    std::fprintf(stderr, "Cannot register exporter: %s\n", error);
    return false;
  }

  registrations_.PushLast(entry);
  return true;
}

void ExporterRegistry::Initialize(
    std::span<const ExporterRegistration> registrations,
    const internal::PrismBindings& bindings, memory::Allocator* allocator,
    const TString& assets, const TString& resources, const TString& metadata) {
  bindings_ = &bindings;
  exporters_ = Array<memory::UniquePtr<AssetExporter>>{allocator};
  extensions_ = Array<Extension>{allocator};
  kinds_ = Array<Kind>{allocator};
  usize count{0};
  for (const auto& entry : registrations) count += entry.extensions.size();
  exporters_.Reserve(registrations.size());
  extensions_.Reserve(count);
  kinds_.Reserve(registrations.size());

  for (const auto& entry : registrations) {
    auto exporter{entry.create()};
    exporter->SetRootAssetPath(assets);
    exporter->SetRootResourcePath(resources);
    exporter->SetRootMetadataPath(metadata);
    for (const auto extension : entry.extensions) {
      extensions_.PushLast(Extension{extension, exporter.get()});
    }
    if (!entry.kind.empty()) {
      kinds_.PushLast(Kind{entry.kind, exporter.get()});
    }
    exporters_.PushLast(std::move(exporter));
  }

  // Sort once before any export jobs run. Both lookups are allocation-free.
  const auto by_name{
      [](const auto& a, const auto& b) { return a.name < b.name; }};
  Sort(extensions_, by_name);
  Sort(kinds_, by_name);
}

void ExporterRegistry::Shutdown() {
  kinds_.Release();
  extensions_.Release();
  exporters_.Release();
  bindings_ = nullptr;
}

const AssetExporter* ExporterRegistry::FindByExtension(
    CTStringView extension) const {
  const auto* owner{FindOwner(extensions_, extension)};
  return owner && owner->IsCompatible(extension) ? owner : nullptr;
}

const AssetExporter* ExporterRegistry::FindByKind(std::string_view kind) const {
  return FindOwner(kinds_, kind);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
