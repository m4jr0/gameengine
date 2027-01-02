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

// GetExtension returns the last suffix without its dot, in lowercase.
// Reserve the metadata suffix so generated sidecars never dispatch.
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
  return !IsSameExtension(extension, kCometEditorAssetMetadataFileExtension);
}

constexpr bool ClaimsExtension(
    std::span<const internal::ExportFormat> formats, CTStringView candidate) {
  for (const auto& format : formats) {
    if (IsSameExtension(format.extension, candidate)) return true;
  }
  return false;
}

constexpr const char* AssetTypeError(const AssetTypes& types) {
  // Exporters without declarations still support ordinary extension dispatch.
  if (types.source_from_record && types.source != asset::AssetType{}) {
    return "a dynamic source cannot declare a fixed type";
  }
  if (types.source != asset::AssetType{} && !IsValidAssetType(types.source)) {
    return "invalid source type";
  }
  if (!types.HasSource() && !types.subassets.empty()) {
    return "subassets require a source type";
  }

  for (usize i{0}; i < types.subassets.size(); ++i) {
    const auto type{types.subassets[i]};
    if (!IsValidAssetType(type)) return "invalid subasset type";
    for (const auto& prior : types.subassets.first(i)) {
      if (type == prior) return "duplicate subasset type";
    }
  }
  return nullptr;
}

constexpr const char* RegistrationError(
    const ExporterRegistration& entry,
    std::span<const ExporterRegistration> previous) {
  if (entry.formats.empty()) return "missing exporter extensions";
  if (entry.kind.find('\0') != std::string_view::npos) {
    return "invalid exporter kind";
  }
  for (const auto& prior : previous) {
    if (!entry.kind.empty() && entry.kind == prior.kind) {
      return "duplicate exporter kind";
    }
  }

  for (usize i{0}; i < entry.formats.size(); ++i) {
    const auto& format{entry.formats[i]};
    const auto extension{format.extension};
    if (!IsValidExtension(extension)) return "invalid exporter extension";
    if (const auto* error{AssetTypeError(format.types)}) {
      return error;
    }
    if (ClaimsExtension(entry.formats.first(i), extension)) {
      return "duplicate exporter extension";
    }
    for (const auto& prior : previous) {
      if (ClaimsExtension(prior.formats, extension)) {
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
const Entry* FindEntry(const Array<Entry>& entries, Key key) {
  const auto index{LowerBoundIndex(
      entries, key,
      [](const Entry& entry, Key value) { return entry.name < value; })};
  if (index == entries.GetSize() || entries[index].name != key) return nullptr;
  return &entries[index];
}
}  // namespace

void Compiler::RegisterBuiltinExporters() {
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

ExporterRegistry::ExporterRegistry(
    std::span<const ExporterRegistration> registrations,
    const internal::PrismBindings& bindings, memory::Allocator* allocator,
    const internal::CompilerPaths& paths)
    : bindings_{bindings},
      exporters_{allocator},
      extensions_{allocator},
      kinds_{allocator} {
  usize count{0};
  for (const auto& entry : registrations) count += entry.formats.size();
  exporters_.Reserve(registrations.size());
  extensions_.Reserve(count);
  kinds_.Reserve(registrations.size());

  for (const auto& entry : registrations) {
    auto exporter{entry.create()};
    exporter->paths_ = &paths;
    for (const auto& format : entry.formats) {
      extensions_.PushLast(
          Extension{format.extension, exporter.get(), &format.types});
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

const ExporterRegistry::Extension* ExporterRegistry::FindExtension(
    CTStringView extension) const {
  const auto* entry{FindEntry(extensions_, extension)};
  return entry && entry->owner->IsCompatible(extension) ? entry : nullptr;
}

const AssetExporter* ExporterRegistry::FindByExtension(
    CTStringView extension) const {
  const auto* entry{FindExtension(extension)};
  return entry ? entry->owner : nullptr;
}

AssetTypes ExporterRegistry::GetAssetTypes(CTStringView extension) const {
  const auto* entry{FindExtension(extension)};
  return entry ? *entry->types : AssetTypes{};
}

const AssetExporter* ExporterRegistry::FindByKind(std::string_view kind) const {
  const auto* entry{FindEntry(kinds_, kind)};
  return entry ? entry->owner : nullptr;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
