// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "shader_exporter.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <utility>

#include "nlohmann/json.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core.h"
#include "comet/data.h"
#include "exporter/shader/utils/shader_export_utils.h"

namespace comet {
namespace tool {
namespace assetc {
bool ShaderExporter::IsCompatible(CTStringView extension) const {
  return extension == COMET_TCHAR("cshader");
}

void ShaderExporter::PopulateFiles(ResourceFilesContext& context) const {
  resource::ShaderResource shader{};
  auto& asset_descr{context.asset_descr};

  const auto shader_resource_id{
      resource::GenerateResourceIdFromPath<resource::ShaderResource>(
          asset_descr.asset_path)};
  shader.id = shader_resource_id.GetValue();
  shader.type_id = resource::ShaderResource::kResourceTypeId;

  ShaderContext shader_context{};
  shader_context.asset_abs_path = asset_descr.asset_abs_path.GetCTStr();

  auto& scheduler{job::Scheduler::Get()};
  {
    job::CounterGuard size_guard{};
    scheduler.KickAndWait(
        job::GenerateIOJobDescr(
            OnShaderSizeRequest, &shader_context, size_guard.GetCounter()));
  }

  shader_context.file_buffer_len = shader_context.file_len + 1;

  auto* allocator{context.allocator};
  shader_context.file =
      allocator->AllocateMany<schar>(shader_context.file_buffer_len);
  COMET_ASSERT(
      shader_context.file != nullptr, "ShaderExporter::PopulateFiles",
      "shader file buffer allocation failed", "buffer_len",
      shader_context.file_buffer_len);

  {
    job::CounterGuard load_guard{};
    scheduler.KickAndWait(
        job::GenerateIOJobDescr(
            OnShaderLoading, &shader_context, load_guard.GetCounter()));
  }

  if (shader_context.file_len == 0) {
    allocator->Deallocate(shader_context.file);
    return;
  }

  COMET_LOG_DEBUG(
      LoggerType::External, "ShaderExporter::PopulateFiles",
      "processing shader", "asset_path", shader_context.asset_abs_path);

  // Malformed input is expected; don't raise a C++ exception on a job fiber.
  const auto shader_file =
      nlohmann::json::parse(shader_context.file, nullptr, false);
  allocator->Deallocate(shader_context.file);

  if (!ReadShaderDescr(shader_file, allocator, shader.descr)) {
    COMET_LOG_ERROR(
        LoggerType::External, "ShaderExporter::PopulateFiles",
        "invalid shader descriptor", "asset_path",
        shader_context.asset_abs_path);
    return;
  }

  auto file{resource::PackShaderResource(shader, compression_mode_, allocator)};
  if (file.data.IsEmpty()) {
    prism::ValidationDiagnostic diagnostic{};
    if (!ValidatePrism(shader.descr, diagnostic)) {
      schar reason[512]{};
      diagnostic.violation.Format(reason, sizeof(reason));
      COMET_LOG_ERROR(
          LoggerType::External, "ShaderExporter::PopulateFiles",
          "invalid shader property", "asset_path",
          shader_context.asset_abs_path, "property",
          diagnostic.GetPath().data(), "error", reason);
    }
    return;
  }

  context.files.PushLast(std::move(file));

  COMET_LOG_DEBUG(
      LoggerType::External, "ShaderExporter::PopulateFiles", "shader processed",
      "asset_path", shader_context.asset_abs_path);
}

void ShaderExporter::OnShaderSizeRequest(job::IOJobParamsHandle params_handle) {
  auto* shader_context{static_cast<ShaderContext*>(params_handle)};
  COMET_ASSERT(
      shader_context != nullptr, "ShaderExporter::OnShaderSizeRequest",
      "shader context is null");

  shader_context->file_len = GetSize(shader_context->asset_abs_path);
}

void ShaderExporter::OnShaderLoading(job::IOJobParamsHandle params_handle) {
  auto* shader_context{static_cast<ShaderContext*>(params_handle)};
  COMET_ASSERT(
      shader_context != nullptr, "ShaderExporter::OnShaderLoading",
      "shader context is null");
  COMET_ASSERT(
      shader_context->file != nullptr, "ShaderExporter::OnShaderLoading",
      "shader file buffer is null");

  ReadStrFromFile(
      shader_context->asset_abs_path, shader_context->file,
      shader_context->file_buffer_len, &shader_context->file_len);
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
