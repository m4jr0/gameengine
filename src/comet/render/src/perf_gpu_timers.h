// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_PERF_GPU_TIMERS_H_
#define COMET_RENDER_PERF_GPU_TIMERS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace comet::render::perf {
enum class GpuPass : unsigned {
  ForwardCull,
  ShadowCull,
  Offscreen,
  Scene,
  Count,
};

inline constexpr auto kGpuPassCount{static_cast<unsigned>(GpuPass::Count)};
inline constexpr auto kGpuQueryCount{2 * kGpuPassCount};

inline bool AreGpuTimersRequested() {
#ifdef _MSC_VER
  char* value{nullptr};
  const auto error{_dupenv_s(&value, nullptr, "COMET_PERF_GPU_TIMERS")};
  const auto enabled{error == 0 && value != nullptr &&
                     std::strcmp(value, "1") == 0};
  std::free(value);
  return enabled;
#else
  const auto* value{std::getenv("COMET_PERF_GPU_TIMERS")};
  return value != nullptr && std::strcmp(value, "1") == 0;
#endif
}

inline std::uint64_t TimestampDelta(std::uint64_t start, std::uint64_t end,
                                    unsigned bits) {
  const auto delta{end - start};
  return bits >= 64 ? delta : delta & ((std::uint64_t{1} << bits) - 1);
}

// All scopes stay outside render passes, including on Vulkan.
template <typename Timer>
class GpuPassScope {
 public:
  GpuPassScope(Timer* timer, GpuPass pass) : timer_{timer}, pass_{pass} {
    if (timer_ != nullptr) {
      timer_->Stamp(pass_, false);
    }
  }

  GpuPassScope(const GpuPassScope&) = delete;
  GpuPassScope& operator=(const GpuPassScope&) = delete;

  ~GpuPassScope() {
    if (timer_ != nullptr) {
      timer_->Stamp(pass_, true);
    }
  }

 private:
  Timer* timer_;
  GpuPass pass_;
};

class GpuPassSummary {
 public:
  explicit GpuPassSummary(const char* label) : label_{label} {}

  void Add(unsigned pass, double nanoseconds) {
    total_ms_[pass] += nanoseconds / 1000000.0;
    ++samples_[pass];
  }

  void NextFrame() {
    if (++frames_ == 120) {
      Print();
    }
  }

  void Print() {
    constexpr std::array names{"forward-cull", "shadow-cull",
                               "offscreen-views", "scene-views"};
    static_assert(names.size() == kGpuPassCount);
    for (unsigned i{0}; i < kGpuPassCount; ++i) {
      if (samples_[i] != 0) {
        std::fprintf(stderr, "[Comet perf] %s GPU %s: %.3f ms avg (%u samples)\n",
                     label_, names[i], total_ms_[i] / samples_[i], samples_[i]);
      }
    }
    frames_ = 0;
    total_ms_.fill(0.0);
    samples_.fill(0);
  }

 private:
  const char* label_;
  unsigned frames_{0};
  std::array<double, kGpuPassCount> total_ms_{};
  std::array<unsigned, kGpuPassCount> samples_{};
};
}  // namespace comet::render::perf

#endif  // COMET_RENDER_PERF_GPU_TIMERS_H_
