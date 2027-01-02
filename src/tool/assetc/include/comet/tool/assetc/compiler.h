// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_ASSETC_COMPILER_H_
#define COMET_TOOL_ASSETC_COMPILER_H_

// External. ///////////////////////////////////////////////////////////////////
#include <array>
#include <span>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/tool/assetc/asset_exporter.h"
#include "prism/schema/value.h"

namespace comet {
namespace tool {
namespace assetc {
// Optional game state borrowed for one cook. Both hooks run on the calling
// thread with Comet's default allocator attached. Initialize runs before the
// workers start. After successful setup, Shutdown runs once after they join,
// including on export failure. Failed setup must unwind its own work.
struct CompilerHooks {
  void* user_data{nullptr};
  bool (*initialize)(memory::Allocator&, void*) noexcept {nullptr};
  void (*shutdown)(void*) noexcept {nullptr};
};

// Paths are borrowed, null-terminated UTF-8 strings. A null metadata path
// keeps metadata beside the source assets.
struct CompilerOptions {
  const char* asset_path{"assets"};
  const char* resource_path{"resources"};
  const char* metadata_path{nullptr};
  bool force{false};
  CompilerHooks hooks{};
};

namespace internal {
struct PrismBindings {
  prism::schema::ValueCodec codec{};
  nlohmann::json revisions = nlohmann::json::object();
};

struct ExportFormat {
  CTStringView extension{COMET_TCHAR("")};
  AssetTypes types{};
};

// Evaluate each declaration once. Registration and all subsequent cooks
// share the exact same immutable types, including their backing storage.
template <typename T>
inline constexpr auto kExportFormats{[]() consteval {
  std::array<ExportFormat, std::size(T::kExtensions)> formats{};
  for (usize i{0}; i < formats.size(); ++i) {
    const auto extension{T::kExtensions[i]};
    formats[i] = {extension, T::DescribeAssetTypes(extension)};
  }
  return formats;
}()};

// Registration borrows static declarations. Instances belong to a single cook.
struct ExporterRegistration {
  std::string_view kind{};
  std::span<const ExportFormat> formats{};
  memory::UniquePtr<AssetExporter> (*create)(){nullptr};
};
}  // namespace internal

// Standalone compiler for tool executables. Compile owns Comet's process-wide
// services until all export jobs finish. Call it from the main thread with
// no engine or other compiler running.
class Compiler {
 public:
  // Construction installs Comet's exporters and native layouts. Extend them
  // on the main thread before cooking. Failed additions leave them intact.
  Compiler();
  Compiler(const Compiler&) = delete;
  Compiler& operator=(const Compiler&) = delete;

  // Declare static constexpr CTStringView kExtensions[] with lowercase
  // suffixes without dots. DescribeAssetTypes supplies the semantic types.
  // An optional kReferenceKind serves existing string-based references.
  template <typename T>
    requires(is_base_of_v<AssetExporter, T> && is_default_constructible_v<T>)
  [[nodiscard]] bool RegisterExporter() {
    if (frozen_) return false;
    return AddExporter(Describe<T>());
  }

  // Layouts are keyed by the fully qualified name of an extern type.
  [[nodiscard]] bool RegisterLayout(
      std::string_view name, prism::schema::NativeLayout layout);

  // Supply kName, kLayout and a nonzero kRevision. Bump kRevision when
  // changing callback behavior. Encode and Decode are a pair. Validate is
  // optional and also works on its own with the standard wire layout.
  template <typename T>
  [[nodiscard]] bool RegisterCodec() {
    static_assert(T::kRevision > 0, "A native codec needs a positive revision");
    static_assert(
        requires { &T::Validate; } || requires { &T::Encode; },
        "Provide Validate or an Encode/Decode pair");
    prism::schema::NativeCodec native{.layout = T::kLayout};
    if constexpr (requires { &T::Encode; }) native.encode = T::Encode;
    if constexpr (requires { &T::Decode; }) native.decode = T::Decode;
    if constexpr (requires { &T::Validate; }) native.validate = T::Validate;
    return RegisterCodec(T::kName, native, T::kRevision);
  }

  [[nodiscard]] bool RegisterCodec(
      std::string_view name, const prism::schema::NativeCodec& native,
      u64 revision);

  // Borrowed for this compiler's lifetime. Exporters should use the
  // context overload so incremental cooks also track codec revisions.
  [[nodiscard]] const prism::schema::ValueCodec& GetValueCodec() const {
    return bindings_.codec;
  }

  [[nodiscard]] bool Compile(const CompilerOptions& options);

  // CLI paths override the supplied defaults. Help and invalid arguments
  // return before starting Comet or invoking game hooks.
  [[nodiscard]] int Run(
      int argc, const char* const* argv, CompilerOptions defaults = {});

 private:
  void RegisterBuiltinExporters();

  template <typename T>
  static consteval internal::ExporterRegistration Describe() {
    return {
        T::kReferenceKind, internal::kExportFormats<T>,
        []() -> memory::UniquePtr<AssetExporter> {
          return memory::UniquePtr<AssetExporter>{new T{}};
        }};
  }

  [[nodiscard]] bool AddExporter(const internal::ExporterRegistration& entry);

  [[nodiscard]] bool AddBinding(
      std::string_view name, const prism::schema::NativeCodec& native,
      u64 revision);

  internal::PrismBindings bindings_{};
  memory::SystemAllocator allocator_{};
  Array<internal::ExporterRegistration> registrations_{&allocator_};
  bool frozen_{false};
};
}  // namespace assetc
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_ASSETC_COMPILER_H_
