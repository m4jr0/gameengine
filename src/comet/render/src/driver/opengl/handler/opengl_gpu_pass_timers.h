// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_RENDER_DRIVER_OPENGL_HANDLER_OPENGL_GPU_PASS_TIMERS_H_
#define COMET_RENDER_DRIVER_OPENGL_HANDLER_OPENGL_GPU_PASS_TIMERS_H_

#include "glad/glad.h"

#include "../../../perf_gpu_timers.h"

namespace comet::render::gl {
class GpuPassTimers {
 public:
  GpuPassTimers() {
    if (glQueryCounter == nullptr || glGetQueryObjectui64v == nullptr) {
      return;
    }

    glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &bits_);
    if (bits_ <= 0) {
      return;
    }

    for (auto& frame : frames_) {
      glGenQueries(static_cast<GLsizei>(frame.ids.size()), frame.ids.data());
    }
  }

  ~GpuPassTimers() {
    if (bits_ <= 0) {
      return;
    }

    for (auto& frame : frames_) {
      ReadIfReady(frame);
      glDeleteQueries(static_cast<GLsizei>(frame.ids.size()), frame.ids.data());
    }
    summary_.Print();
  }

  bool IsSupported() const { return bits_ > 0; }

  void BeginFrame() {
    current_ = nullptr;
    for (auto& frame : frames_) {
      ReadIfReady(frame);
      if (current_ == nullptr && frame.used == 0) {
        current_ = &frame;
      }
    }
    summary_.NextFrame();
  }

  void Stamp(perf::GpuPass pass, bool end) {
    if (current_ == nullptr) {
      return;
    }

    const auto index{2 * static_cast<unsigned>(pass) + (end ? 1u : 0u)};
    glQueryCounter(current_->ids[index], GL_TIMESTAMP);
    current_->used |= 1u << index;
  }

 private:
  struct FrameQueries {
    std::array<GLuint, perf::kGpuQueryCount> ids{};
    unsigned used{0};
  };

  void ReadIfReady(FrameQueries& frame) {
    if (frame.used == 0) {
      return;
    }

    for (unsigned i{0}; i < perf::kGpuQueryCount; ++i) {
      if ((frame.used & (1u << i)) != 0) {
        GLint available{GL_FALSE};
        glGetQueryObjectiv(frame.ids[i], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available == GL_FALSE) {
          return;  // A busy GPU never turns profiling into a synchronous wait.
        }
      }
    }

    for (unsigned i{0}; i < perf::kGpuPassCount; ++i) {
      const auto begin{2 * i};
      const auto end{begin + 1};
      if ((frame.used & (3u << begin)) != (3u << begin)) {
        continue;
      }

      GLuint64 timestamps[2]{};
      glGetQueryObjectui64v(frame.ids[begin], GL_QUERY_RESULT, timestamps);
      glGetQueryObjectui64v(frame.ids[end], GL_QUERY_RESULT, timestamps + 1);
      const auto delta{perf::TimestampDelta(timestamps[0], timestamps[1],
                                            static_cast<unsigned>(bits_))};
      summary_.Add(i, static_cast<double>(delta));
    }
    frame.used = 0;
  }

  GLint bits_{0};
  std::array<FrameQueries, 8> frames_{};
  FrameQueries* current_{nullptr};
  perf::GpuPassSummary summary_{"OpenGL"};
};
}  // namespace comet::render::gl

#endif  // COMET_RENDER_DRIVER_OPENGL_HANDLER_OPENGL_GPU_PASS_TIMERS_H_
