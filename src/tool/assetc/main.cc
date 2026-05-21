// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iterator>
////////////////////////////////////////////////////////////////////////////////

#include "asset_processor.h"
#include "comet/core.h"
#include "comet/core/job/job_utils.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
enum class ArgumentResult { Success, Help, Invalid };

enum OptionIndex : usize {
  kHelpOptionIndex,
  kForceOptionIndex,
  kAssetsOptionIndex,
  kResourcesOptionIndex,
  kMetadataOptionIndex,
};

struct Arguments {
  TString asset_path{};
  TString resource_path{};
  TString metadata_path{};
  bool force{false};
};

struct ExportRun {
  const Arguments& arguments;
  memory::Allocator& allocator;
  bool success{false};
};

void PrintUsage() {
  std::puts("Usage: assetc [-a PATH] [-r PATH] [-m PATH] [-f] [-h]");
  std::puts("  -f, --force       Reprocess assets even when unchanged");
  std::puts("  -h, --help        Show this help");
  std::puts("  -a, --assets      Asset input directory (default: assets)");
  std::puts(
      "  -r, --resources   Compiled resource directory (default: resources)");
  std::puts("  -m, --metadata    Generated metadata (default: beside assets)");
}

ArgumentResult ParseArguments(int argc, char** argv, Arguments& arguments) {
  command_line::Option options[]{
      {
          .name = "help",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'h',
      },
      {
          .name = "force",
          .takes_value = false,
          .is_present = false,
          .value = nullptr,
          .short_name = 'f',
      },
      {
          .name = "assets",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'a',
      },
      {
          .name = "resources",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'r',
      },
      {
          .name = "metadata",
          .takes_value = true,
          .is_present = false,
          .value = nullptr,
          .short_name = 'm',
      },
  };

  const schar* invalid_argument{nullptr};
  const auto result{command_line::Parse(argc, argv, options, std::size(options),
                                        &invalid_argument)};

  if (result != command_line::ParseResult::Success) {
    std::fprintf(stderr, "Invalid argument: %s\n",
                 invalid_argument != nullptr ? invalid_argument : "(null)");
    return ArgumentResult::Invalid;
  }

  if (options[kHelpOptionIndex].is_present) {
    return ArgumentResult::Help;
  }

  const auto& assets{options[kAssetsOptionIndex]};
  const auto& resources{options[kResourcesOptionIndex]};
  const auto& metadata{options[kMetadataOptionIndex]};

  arguments.asset_path =
      GetPathFromUtf8(assets.is_present ? assets.value : "assets");
  arguments.resource_path =
      GetPathFromUtf8(resources.is_present ? resources.value : "resources");

  if (arguments.asset_path.IsEmpty() || arguments.resource_path.IsEmpty()) {
    std::fputs("Asset and resource paths must be valid UTF-8 paths\n", stderr);
    return ArgumentResult::Invalid;
  }

  if (metadata.is_present) {
    arguments.metadata_path = GetPathFromUtf8(metadata.value);

    if (arguments.metadata_path.IsEmpty()) {
      std::fputs("--metadata requires a non-empty directory path\n", stderr);
      return ArgumentResult::Invalid;
    }
  }

  arguments.force = options[kForceOptionIndex].is_present;
  return ArgumentResult::Success;
}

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

bool ResolveOutputPaths(Arguments& arguments) {
  const auto& input{arguments.asset_path};
  auto& resources{arguments.resource_path};
  auto& metadata{arguments.metadata_path};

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
  std::fprintf(stderr, "Cannot create asset output directory: %s\n",
               display_name != nullptr ? display_name : "(native path)");
  return false;
}

bool CreateOutputDirectories(const Arguments& arguments) {
  return CreateOutputDirectory(arguments.resource_path) &&
         (arguments.metadata_path.IsEmpty() ||
          CreateOutputDirectory(arguments.metadata_path));
}

bool PreparePaths(Arguments& arguments) {
  if (!ResolveInputDirectory(arguments.asset_path)) {
    return false;
  }

  if (!ResolveOutputPaths(arguments)) {
    std::fputs(
        "Resource and metadata directories must be separate and outside "
        "the asset input\n",
        stderr);
    return false;
  }

  return CreateOutputDirectories(arguments);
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
  auto& scheduler{job::Scheduler::Get()};
  scheduler.Shutdown();

  memory::DetachDefaultAllocator();

  COMET_LOG_DESTROY();
  stringid::DestroyLabels();
  thread::Thread::DetachMainThread();
}

bool ProcessAssets(const Arguments& arguments, memory::Allocator& allocator) {
  const AssetcConfig config{
      .asset_root = CTStringView{arguments.asset_path},
      .resource_root = CTStringView{arguments.resource_path},
      .metadata_root = CTStringView{arguments.metadata_path},
      .allocator = &allocator,
      .force = arguments.force,
  };

  AssetProcessor processor{};
  processor.Initialize(config);

  const auto success{processor.Refresh()};
  processor.Shutdown();

  return success;
}

void OnExport(job::JobParamsHandle handle) {
  auto& run{*static_cast<ExportRun*>(handle)};

  try {
    run.success = ProcessAssets(run.arguments, run.allocator);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "Asset export failed: %s\n", error.what());
  }

  job::Scheduler::Get().RequestShutdown();
}

bool RunExport(const Arguments& arguments) {
  memory::SystemAllocator allocator{};
  InitializeServices(&allocator);

  // Run on a fiber so exporters can wait for I/O and nested jobs.
  ExportRun run{arguments, allocator};
  job::Scheduler::Get().Run(job::GenerateJobDescr(
      job::JobPriority::High, OnExport, &run,
      job::JobStackSize::ExternalLibrary, nullptr, "asset_export"));

  ShutdownServices();
  return run.success;
}
}  // namespace

int Run(int argc, char** argv) {
  Arguments arguments{};
  const auto result{ParseArguments(argc, argv, arguments)};

  if (result == ArgumentResult::Help) {
    PrintUsage();
    return EXIT_SUCCESS;
  }

  if (result == ArgumentResult::Invalid || !PreparePaths(arguments)) {
    return EXIT_FAILURE;
  }

  return RunExport(arguments) ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet

int main(int argc, char** argv) { return comet::tool::assetc::Run(argc, argv); }
