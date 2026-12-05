// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_OPENGL_OPENGL_TRACE_H_
#define COMET_RENDER_DRIVER_OPENGL_OPENGL_TRACE_H_

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace comet::render::gl::trace {
inline unsigned ParseFrameLimit(std::string_view value) noexcept {
  if (value.empty()) {
    return 0;
  }

  unsigned count{0};
  const auto [end, error]{
      std::from_chars(value.data(), value.data() + value.size(), count)};
  return error == std::errc{} && end == value.data() + value.size() ? count : 0;
}

inline unsigned GetFrameLimit() noexcept {
  static const auto limit{[] {
#ifdef _MSC_VER
    char* value{nullptr};
    const auto result{_dupenv_s(&value, nullptr, "COMET_OPENGL_TRACE")};
    const auto count{result == 0 && value ? ParseFrameLimit(value) : 0u};
    std::free(value);
    return count;
#else
    const auto* value{std::getenv("COMET_OPENGL_TRACE")};
    return value ? ParseFrameLimit(value) : 0u;
#endif
  }()};
  return limit;
}

// The OpenGL driver and its handlers run on the same thread.
inline thread_local bool is_tracing_frame{false};
inline thread_local unsigned long long frame_number{0};

class FrameScope {
 public:
  explicit FrameScope(std::uint64_t frame) noexcept {
    is_tracing_frame = frame < GetFrameLimit();
    frame_number = static_cast<unsigned long long>(frame);
  }

  ~FrameScope() { is_tracing_frame = false; }

  FrameScope(const FrameScope&) = delete;
  FrameScope& operator=(const FrameScope&) = delete;
};

inline void Startup(const char* stage, const char* detail = "") noexcept {
  if (GetFrameLimit() != 0) {
    std::fprintf(stderr, "[OpenGL trace] startup %s %s\n", stage, detail);
    std::fflush(stderr);
  }
}

inline void Stage(const char* stage, const char* phase,
                  const char* count_label = nullptr,
                  std::uint64_t count = 0) noexcept {
  if (!is_tracing_frame) {
    return;
  }

  if (count_label != nullptr) {
    std::fprintf(stderr, "[OpenGL trace] frame=%llu %s %s %s=%llu\n",
                 frame_number, stage, phase, count_label,
                 static_cast<unsigned long long>(count));
  } else {
    std::fprintf(stderr, "[OpenGL trace] frame=%llu %s %s\n", frame_number,
                 stage, phase);
  }

  // Bypass the async engine logger: the last marker matters if a call stalls.
  std::fflush(stderr);
}
}  // namespace comet::render::gl::trace

#endif  // COMET_RENDER_DRIVER_OPENGL_OPENGL_TRACE_H_
