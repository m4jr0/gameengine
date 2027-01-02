// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/tool/assetc/asset_exporter.h"
////////////////////////////////////////////////////////////////////////////////

#include "asset.h"
#include "asset_utils.h"
#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"
#include "comet/core/logger/logging.h"
#include "comet/core/string/c_string.h"
#include "comet/core/type_trait.h"
#include "comet/data/resource/label/common_label.h"
#include "comet/data/resource/resource_file.h"
#include "exporter/exporter_registry.h"
#include "exporter/prism/comet_bindings.h"

#ifdef COMET_FIBER_DEBUG_LABEL
#include "comet/core/fiber/fiber.h"
#endif  // COMET_FIBER_DEBUG_LABEL

namespace comet {
namespace tool {
namespace assetc {
AssetTypes ResourceFilesContext::GetAssetTypes(CTStringView path) const {
  return exporters.GetAssetTypes(GetExtension(path));
}

const prism::schema::ValueCodec& ResourceFilesContext::GetValueCodec(
    const prism::schema::Registry& registry) {
  const auto& bindings{exporters.GetBindings()};
  TrackCodecs(bindings, registry, asset_descr.metadata);
  return bindings.codec;
}

TString ResourceFilesContext::TrackDependency(
    const std::string& path, DependencyKind kind) {
  auto file{TrackAssetInput(
      asset_root_, path, asset_descr.metadata[kAssetInputsKey])};
  if (file.IsEmpty()) {
    dependency_failed_ = true;
    COMET_LOG_ERROR(
        LoggerType::External, "ResourceFilesContext::TrackDependency",
        "missing or invalid dependency", "path", path.c_str());
  } else if (kind == DependencyKind::Content) {
    // The strongest use wins, even if a later use only stores the path.
    asset_descr.metadata[kContentInputsKey][path] = 0;
  }
  return file;
}

const TString& AssetExporter::GetRootResourcePath() const {
  return paths_->resource_path;
}

const TString& AssetExporter::GetRootAssetPath() const {
  return paths_->asset_path;
}

const TString& AssetExporter::GetRootMetadataPath() const {
  return paths_->GetMetadataRoot();
}

bool AssetExporter::Prepare(ResourceFilesContext& context) const {
  auto& descr{context.asset_descr};
  const auto stamp{GetAssetStamp(descr.asset_abs_path)};
  if (!stamp) return false;
  descr.metadata = SetAndGetMetadata(descr.metadata_path);
  // Rebuild the dependency set on each cook, dropping obsolete inputs.
  descr.metadata.erase(kAssetInputsKey);
  descr.metadata.erase(kAssetInputTypesKey);
  descr.metadata.erase(kContentInputsKey);
  descr.metadata.erase(kPrismCodecsKey);
  descr.metadata[kSourceStampKey] = *stamp;
  descr.metadata[kResourceFileVersionKey] = resource::kResourceFileVersion;
  descr.metadata[kCometEditorAssetMetadataKeyResourceLayout] =
      kResourceLayoutRevision;
  descr.metadata[kCometEditorAssetMetadataKeyCompressionMode] =
      compression_mode_ == resource::CompressionMode::Lz4
          ? kCometResourceCompressionModeLz4.data()
          : kCometResourceCompressionModeNone.data();

  // PopulateFiles may schedule jobs internally; it must finish before the
  // resource files and metadata are written or their storage is released.
  PopulateFiles(context);
  if (context.dependency_failed_) return false;

  if (context.files.IsEmpty() && !context.source_only) {
    COMET_LOG_WARNING(
        LoggerType::External, "AssetExporter::Prepare",
        "asset produced no resources", "asset_path", descr.asset_abs_path);
    return false;
  }

  // An empty set distinguishes reference-only cooks from older metadata
  // that didn't distinguish the two kinds of dependencies.
  if (descr.metadata.contains(kAssetInputsKey) &&
      !descr.metadata.contains(kContentInputsKey)) {
    descr.metadata[kContentInputsKey] = nlohmann::json::object();
  }
  return true;
}

bool AssetExporter::Publish(ResourceFilesContext& context) const {
  auto& descr{context.asset_descr};
  auto resource_files = nlohmann::json::array();
  constexpr auto kBufferSize{GetCharCount<resource::RawResourceId>() + 1};
  schar buffer[kBufferSize]{'\0'};
  usize out_len{0};

  for (const auto& resource_file : context.files) {
    ConvertToStr(resource_file.resource_id, buffer, kBufferSize, &out_len);
    resource_files.push_back(std::string{buffer, out_len});

    if (!resource::SaveResourceFile(
            GenerateResourcePath(GetRootResourcePath(),
                                 resource_file.resource_id),
            resource_file)) {
      COMET_LOG_ERROR(
          LoggerType::External, "AssetExporter::Publish",
          "resource file save failed", "resource_id",
          resource_file.resource_id);
      return false;
    }
  }

  descr.metadata[kCometEditorAssetMetadataKeyResourceFiles] = resource_files;
  return SaveMetadata(descr.metadata_path, descr.metadata);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
