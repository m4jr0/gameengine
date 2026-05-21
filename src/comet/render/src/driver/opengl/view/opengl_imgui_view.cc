// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_render_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/render/driver/opengl/view/opengl_imgui_view.h"
////////////////////////////////////////////////////////////////////////////////

#ifdef COMET_IMGUI
// External. ///////////////////////////////////////////////////////////////////
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/platform/input/glfw_input_backend.h"
#include "comet/render/debug_ui_registry.h"
#include "comet/runtime/profiler/profiler.h"

namespace comet {
namespace render {
namespace gl {
ImGuiView::ImGuiView(const ImGuiViewDescr& descr)
    : View{descr}, window_{descr.window} {
  COMET_ASSERT(window_ != nullptr, "ImGuiView::ImGuiView", "window is null");
}

void ImGuiView::Prepare(const ViewUpdate&) {
  COMET_PROFILE("ImGuiView::Prepare");

  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();

  DrawDebugUi();

  ImGui::Render();
}

void ImGuiView::Begin(const ViewUpdate&) { COMET_PROFILE("ImGuiView::Begin"); }

void ImGuiView::Draw(const ViewUpdate&) {
  COMET_PROFILE("ImGuiView::Draw");

  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiView::End(const ViewUpdate&) { COMET_PROFILE("ImGuiView::End"); }

void ImGuiView::OnInitialize() {
#ifdef COMET_DEBUG
  IMGUI_CHECKVERSION();
#endif  // COMET_DEBUG

  ImGui::CreateContext();
  ImGui_ImplGlfw_InitForOpenGL(window_->GetHandle(), false);
  ImGui_ImplOpenGL3_Init();
  ImGui::StyleColorsDark();
  input::GlfwInputBackend::SetImGuiReady(true);
}

void ImGuiView::OnDestroy() {
  input::GlfwInputBackend::SetImGuiReady(false);
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  window_ = nullptr;
}

void ImGuiView::DrawDebugUi() const {
#if defined(COMET_DEBUG) && defined(COMET_IMGUI)
  DebugUiRegistry::Get().Draw();
#endif  // defined(COMET_DEBUG) && defined(COMET_IMGUI)
}
}  // namespace gl
}  // namespace render
}  // namespace comet
#endif  // COMET_IMGUI
