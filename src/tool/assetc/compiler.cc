// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/tool/assetc/compiler.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <atomic>
#include <cstdio>
#include <exception>
////////////////////////////////////////////////////////////////////////////////

#include "asset_processor.h"
#include "comet/core.h"
#include "comet/core/job/job_utils.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
using internal::CompilerPaths;

struct ExportRun {
  CookConfig config;
  bool success{false};
};

bool ResolveInputDirectory(TString& path) {
  path = GetCanonicalPath(path);

  if (path.IsEmpty() || !IsDirectory(path)) {
    std::fputs("Asset input must be an existing directory\n", stderr);
    return false;
  }

  return true;
}

bool ResolveOutputPath(TString& path, CTStringView input) {
  path = GetCanonicalPath(path, true);
  return !path.IsEmpty() && !IsPathWithin(path, input);
}

bool ResolveOutputPaths(CompilerPaths& paths) {
  const auto& input{paths.asset_path};
  auto& resources{paths.resource_path};
  auto& metadata{paths.metadata_path};

  if (!ResolveOutputPath(resources, input)) {
    return false;
  }

  if (metadata.IsEmpty()) {
    return true;
  }

  return ResolveOutputPath(metadata, input) &&
         !IsPathWithin(metadata, resources) &&
         !IsPathWithin(resources, metadata);
}

bool CreateOutputDirectory(CTStringView path) {
  if (IsDirectory(path) || (CreateDirectory(path, true) && IsDirectory(path))) {
    return true;
  }

  const NarrowPathBuffer name{path};
  const auto* display_name{name.GetData()};
  std::fprintf(
      stderr, "Cannot create asset output directory: %s\n",
      display_name != nullptr ? display_name : "(native path)");
  return false;
}

bool CreateOutputDirectories(const CompilerPaths& paths) {
  return CreateOutputDirectory(paths.resource_path) &&
         (paths.metadata_path.IsEmpty() ||
          CreateOutputDirectory(paths.metadata_path));
}

bool PreparePaths(const CompilerOptions& options, CompilerPaths& paths) {
  paths.asset_path = GetPathFromUtf8(options.asset_path);
  paths.resource_path = GetPathFromUtf8(options.resource_path);
  if (paths.asset_path.IsEmpty() || paths.resource_path.IsEmpty()) {
    std::fputs("Asset and resource paths must be valid UTF-8 paths\n", stderr);
    return false;
  }

  if (options.metadata_path != nullptr) {
    paths.metadata_path = GetPathFromUtf8(options.metadata_path);
    if (paths.metadata_path.IsEmpty()) {
      std::fputs("--metadata requires a non-empty directory path\n", stderr);
      return false;
    }
  }

  if (!ResolveInputDirectory(paths.asset_path)) {
    return false;
  }

  if (!ResolveOutputPaths(paths)) {
    std::fputs(
        "Resource and metadata directories must be separate and outside "
        "the asset input\n",
        stderr);
    return false;
  }

  Clean(paths.asset_path);
  Clean(paths.resource_path);
  if (!paths.metadata_path.IsEmpty()) Clean(paths.metadata_path);
  return CreateOutputDirectories(paths);
}

job::SchedulerConfig GenerateSchedulerConfig(memory::Allocator* allocator) {
  job::SchedulerConfig scheduler_config{};
  scheduler_config.allocators.job_queue_allocator = allocator;
  scheduler_config.allocators.worker_allocator = allocator;
  scheduler_config.allocators.fiber_queue_allocator = allocator;
  scheduler_config.allocators.fiber_object_allocator = allocator;
  scheduler_config.allocators.fiber_stack_allocator = allocator;
  scheduler_config.allocators.fiber_life_cycle_allocator = allocator;
  scheduler_config.allocators.counter_queue_allocator = allocator;
  scheduler_config.allocators.counter_allocator = allocator;
  scheduler_config.allocators.main_thread_queue_allocator = allocator;

  scheduler_config.job_queue_capacity = 1024;
  scheduler_config.counter_count = 256;
  scheduler_config.large_fiber_count = 32;
  scheduler_config.gigantic_fiber_count = 4;

#ifdef COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT
  scheduler_config.external_library_fiber_count = 2;
#endif  // COMET_FIBER_EXTERNAL_LIBRARY_SUPPORT

  scheduler_config.fiber_life_cycle_queue_capacity = 128;

  scheduler_config.forced_fiber_worker_count = 2;
  scheduler_config.forced_io_worker_count = 2;
  scheduler_config.default_io_worker_count = 2;
  scheduler_config.promotion_interval = 1000;

  return scheduler_config;
}

void InitializeServices(memory::Allocator* allocator) {
  thread::Thread::AttachMainThread();
  COMET_LOG_INITIALIZE();

  memory::AttachDefaultAllocator(allocator);
  stringid::InitializeLabels(*allocator);

  auto& scheduler{job::Scheduler::Get()};
  scheduler.Configure(GenerateSchedulerConfig(allocator));
  scheduler.Initialize();
}

void ShutdownServices() {
  memory::DetachDefaultAllocator();

  COMET_LOG_DESTROY();
  stringid::DestroyLabels();
  thread::Thread::DetachMainThread();
}

// Keep service teardown paired with initialization across early returns.
class CompilerSession {
 public:
  CompilerSession(memory::Allocator& allocator, const CompilerHooks& hooks)
      : hooks_{hooks} {
    InitializeServices(&allocator);
    ready_ =
        !hooks_.initialize || hooks_.initialize(allocator, hooks_.user_data);
  }

  CompilerSession(const CompilerSession&) = delete;
  CompilerSession& operator=(const CompilerSession&) = delete;

  ~CompilerSession() {
    job::Scheduler::Get().Shutdown();
    if (ready_ && hooks_.shutdown) hooks_.shutdown(hooks_.user_data);
    ShutdownServices();
  }

  [[nodiscard]] bool IsReady() const { return ready_; }

 private:
  CompilerHooks hooks_{};
  bool ready_{false};
};

void OnExport(job::JobParamsHandle handle) {
  auto& run{*static_cast<ExportRun*>(handle)};

  try {
    AssetProcessor processor{run.config};
    run.success = processor.Refresh();
  } catch (const std::exception& error) {
    std::fprintf(stderr, "Asset export failed: %s\n", error.what());
  } catch (...) {
    std::fputs("Asset export failed with an unknown exception\n", stderr);
  }

  job::Scheduler::Get().RequestShutdown();
}
}  // namespace

bool Compiler::Compile(const CompilerOptions& options) {
  // All compiler instances share the scheduler, logger and main thread.
  // Reject overlapping calls, including a recursive cook from a game hook.
  static std::atomic_flag active{};
  if (active.test_and_set()) {
    std::fputs("An asset compiler is already running\n", stderr);
    return false;
  }
  struct Release {
    ~Release() { active.clear(); }
  } release{};

  CompilerPaths paths{};
  if (!PreparePaths(options, paths)) return false;

  frozen_ = true;

  // The paths and allocator outlive the export fiber and its nested jobs.
  ExportRun run{
      .config = {
          .paths = paths,
          .allocator = allocator_,
          .registrations = {registrations_.GetData(), registrations_.GetSize()},
          .bindings = bindings_,
          .user_data = options.hooks.user_data,
          .force = options.force,
      }};
  // The export job can finish on a worker. Join it before reading its
  // result or releasing the borrowed configuration.
  {
    const CompilerSession session{allocator_, options.hooks};
    if (!session.IsReady()) {
      std::fputs("Game asset compiler initialization failed\n", stderr);
      return false;
    }

    job::Scheduler::Get().Run(
        job::GenerateJobDescr(
            job::JobPriority::High, OnExport, &run,
            job::JobStackSize::ExternalLibrary, nullptr, "asset_export"));
  }

  return run.success;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet
