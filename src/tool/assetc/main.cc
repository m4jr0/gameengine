// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "assetc_pch.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "asset_processor.h"
#include "comet/core.h"
#include "comet/core/job/job_utils.h"

namespace comet {
namespace tool {
namespace assetc {
namespace {
enum class ArgumentResult { Success, Help, Invalid };

struct Arguments {
  std::filesystem::path asset_path{};
  std::filesystem::path resource_path{};
  std::filesystem::path metadata_path{};
  bool force{false};
};

void PrintUsage() {
  std::puts("Usage: assetc [-a PATH] [-r PATH] [-m PATH] [-f] [-h]");
  std::puts("  -f, --force       Reprocess assets even when unchanged");
  std::puts("  -h, --help        Show this help");
  std::puts("  -a, --assets      Asset input directory (default: assets)");
  std::puts("  -r, --resources   Compiled resource directory (default: resources)");
  std::puts("  -m, --metadata    Generated metadata (default: beside assets)");
}

std::filesystem::path ToNativePath(const schar* utf8) {
  return std::filesystem::path{std::u8string{utf8, utf8 + std::strlen(utf8)}};
}

ArgumentResult ParseArguments(int argc, char** argv, Arguments& arguments) {
  command_line::Option options[]{
      {"help", false, false, nullptr, 'h'},
      {"force", false, false, nullptr, 'f'},
      {"assets", true, false, nullptr, 'a'},
      {"resources", true, false, nullptr, 'r'},
      {"metadata", true, false, nullptr, 'm'},
  };
  const schar* invalid_argument{nullptr};
  const auto result{command_line::Parse(
      argc, argv, options, sizeof(options) / sizeof(options[0]),
      &invalid_argument)};
  if (result != command_line::ParseResult::Success) {
    std::fprintf(stderr, "Invalid argument: %s\n",
                 invalid_argument != nullptr ? invalid_argument : "(null)");
    return ArgumentResult::Invalid;
  }
  if (options[0].is_present) {
    return ArgumentResult::Help;
  }
  // Convert UTF-8 paths to native paths.
  arguments.asset_path = ToNativePath(
      options[2].is_present ? options[2].value : "assets");
  arguments.resource_path = ToNativePath(
      options[3].is_present ? options[3].value : "resources");
  if (options[4].is_present) {
    arguments.metadata_path = ToNativePath(options[4].value);
    if (arguments.metadata_path.empty()) {
      std::fputs("--metadata requires a non-empty directory path\n", stderr);
      return ArgumentResult::Invalid;
    }
  }
  arguments.force = options[1].is_present;
  return ArgumentResult::Success;
}

bool IsWithin(const std::filesystem::path& path,
              const std::filesystem::path& root) {
  return std::mismatch(root.begin(), root.end(), path.begin(), path.end())
             .first == root.end();
}

bool PreparePaths(Arguments& arguments) {
  namespace fs = std::filesystem;
  std::error_code error;
  arguments.asset_path = fs::canonical(arguments.asset_path, error);
  if (error || !fs::is_directory(arguments.asset_path, error)) {
    std::fputs("Asset input must be an existing directory\n", stderr);
    return false;
  }

  auto prepare_output = [&](fs::path& path) {
    // Resolve existing path components before checking the source tree boundary.
    // absolute() also handles a relative path that doesn't exist yet.
    path = fs::absolute(path, error);
    if (error) {
      return false;
    }
    path = fs::weakly_canonical(path, error);
    return !error && !IsWithin(path, arguments.asset_path);
  };

  if (!prepare_output(arguments.resource_path) ||
      (!arguments.metadata_path.empty() &&
       (!prepare_output(arguments.metadata_path) ||
        IsWithin(arguments.metadata_path, arguments.resource_path) ||
        IsWithin(arguments.resource_path, arguments.metadata_path)))) {
    std::fputs("Resource and metadata directories must be separate and outside "
               "the asset input\n", stderr);
    return false;
  }

  fs::create_directories(arguments.resource_path, error);
  if (!error && !arguments.metadata_path.empty()) {
    fs::create_directories(arguments.metadata_path, error);
  }
  if (error) {
    std::fprintf(stderr, "Cannot create asset output directory: %s\n",
                 error.message().c_str());
    return false;
  }
  return true;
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
#endif
  scheduler_config.fiber_life_cycle_queue_capacity = 128;
  scheduler_config.forced_fiber_worker_count = 2;
  scheduler_config.forced_io_worker_count = 2;
  scheduler_config.default_io_worker_count = 2;
  scheduler_config.promotion_interval = 1000;

  return scheduler_config;
}

void InitializeServices(memory::Allocator* allocator,
                        job::SchedulerConfig& scheduler_config) {
  thread::Thread::AttachMainThread();
  COMET_LOG_INITIALIZE();

  memory::AttachDefaultAllocator(allocator);

  InitializeFileSystem({
      .get_scratch_allocator = []() -> memory::Allocator* {
        return &memory::GetDefaultAllocator();
      },
  });

  auto& scheduler{job::Scheduler::Get()};
  scheduler.AttachConfig(scheduler_config);
  scheduler.Initialize();
}

void ShutdownServices() {
  auto& scheduler{job::Scheduler::Get()};
  scheduler.Shutdown();
  scheduler.DetachConfig();

  ShutdownFileSystem();
  memory::DetachDefaultAllocator();

  COMET_LOG_DESTROY();
  thread::Thread::DetachMainThread();
}

bool ProcessAssets(const Arguments& arguments, memory::Allocator* allocator) {
  AssetcConfig config{};
  config.asset_root = CTStringView{arguments.asset_path.c_str()};
  config.resource_root = CTStringView{arguments.resource_path.c_str()};
  config.metadata_root = CTStringView{arguments.metadata_path.c_str()};
  config.allocator = allocator;
  config.force = arguments.force;

  AssetProcessor processor{};
  processor.Initialize(config);
  const auto success{processor.Refresh()};
  processor.Shutdown();
  return success;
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

  memory::SystemAllocator allocator{};
  auto scheduler_config{GenerateSchedulerConfig(&allocator)};
  InitializeServices(&allocator, scheduler_config);
  struct ExportRun {
    const Arguments* arguments;
    memory::Allocator* allocator;
    bool success{false};
  } run{&arguments, &allocator};

  // Exporters wait for IO and nested jobs, so just initializing the scheduler
  // is not enough. Run the export from a fiber and let the workers service it.
  job::Scheduler::Get().Run(job::GenerateJobDescr(
      job::JobPriority::High,
      [](job::JobParamsHandle handle) {
        auto& current{*static_cast<ExportRun*>(handle)};
        try {
          current.success = ProcessAssets(*current.arguments, current.allocator);
        } catch (const std::exception& error) {
          std::fprintf(stderr, "Asset export failed: %s\n", error.what());
        }
        job::Scheduler::Get().RequestShutdown();
      },
      &run, job::JobStackSize::ExternalLibrary, nullptr, "asset_export"));
  ShutdownServices();
  return run.success ? EXIT_SUCCESS : EXIT_FAILURE;
}
}  // namespace assetc
}  // namespace tool
}  // namespace comet

int main(int argc, char** argv) {
  return comet::tool::assetc::Run(argc, argv);
}
