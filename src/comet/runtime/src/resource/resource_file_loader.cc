// runtime/resource/resource_file_loader.cc

// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_runtime_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/runtime/resource/resource_file_loader.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <fstream>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/job/job.h"
#include "comet/core/job/job_utils.h"
#include "comet/core/job/scheduler.h"

namespace comet {
namespace resource {
bool LoadResourceFile(TString path, ResourceFile& file) {
  COMET_ASSERT(!path.IsEmpty(), "resource::LoadResourceFile", "path is empty");

  struct JobParams {
    CTStringView path;
    ResourceFile& file;
    std::ifstream stream{};
    bool success{false};
  } params{path, file};

  // The path is owned by this invocation while other fibers run on the worker.
  auto& scheduler{job::Scheduler::Get()};
  {
    job::CounterGuard guard{};
    scheduler.KickAndWait(job::GenerateIOJobDescr(
        [](job::IOJobParamsHandle handle) {
          auto& params{*static_cast<JobParams*>(handle)};
          params.success =
              ReadResourceFileHeader(params.path, params.stream, params.file);
        },
        &params, guard.GetCounter()));
  }
  if (!params.success) {
    return false;
  }

  // Resource buffers use fiber-only allocators. Allocate on the caller's fiber;
  // the I/O worker only fills the buffers and closes the stream.
  file.descr.Resize(file.packed_descr_size);
  file.data.Resize(file.packed_data_size);
  {
    job::CounterGuard guard{};
    scheduler.KickAndWait(job::GenerateIOJobDescr(
        [](job::IOJobParamsHandle handle) {
          auto& params{*static_cast<JobParams*>(handle)};
          params.success =
              ReadResourceFilePayload(params.path, params.stream, params.file);
        },
        &params, guard.GetCounter()));
  }
  return params.success;
}
}  // namespace resource
}  // namespace comet
