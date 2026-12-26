// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_render_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/render/driver/vulkan/vulkan_swapchain.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdio>
#include <cstdlib>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/math/math_scalar.h"
#include "comet/render/driver/vulkan/utils/vulkan_image_utils.h"
#include "comet/render/driver/vulkan/utils/vulkan_initializer_utils.h"
#include "comet/render/driver/vulkan/vulkan_alloc.h"
#include "comet/render/driver/vulkan/vulkan_debug.h"
#include "comet/render/driver/vulkan/vulkan_device.h"
#include "comet/runtime/frame/frame_container.h"
#include "comet/runtime/profiler/profiler.h"

namespace comet {
namespace render {
namespace vk {
namespace {
void RequireWsiSuccess(VkResult result, const char* operation) {
  if (result != VK_SUCCESS) {
    // These are runtime failures, not debug-only invariants. Do not continue
    // with invalid Vulkan handles or uninitialized query results in Release.
    std::fprintf(stderr, "Vulkan WSI: %s failed (VkResult %d)\n", operation,
                 static_cast<int>(result));
    std::abort();
  }
}
}  // namespace

void QuerySwapchainSupportDetails(VkPhysicalDevice physical_device_handle,
                                  VkSurfaceKHR surface_handle,
                                  SwapchainSupportDetails& details) {
  COMET_ASSERT(physical_device_handle != VK_NULL_HANDLE,
               "vulkan_swapchain::QuerySwapchainSupportDetails",
               "physical device handle is invalid");
  COMET_ASSERT(surface_handle != VK_NULL_HANDLE,
               "vulkan_swapchain::QuerySwapchainSupportDetails",
               "surface handle is invalid");

  RequireWsiSuccess(
      vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
          physical_device_handle, surface_handle, &details.capabilities),
      "surface capabilities query");

  u32 format_count{0};
  RequireWsiSuccess(
      vkGetPhysicalDeviceSurfaceFormatsKHR(
          physical_device_handle, surface_handle, &format_count, nullptr),
      "surface format count query");
  details.formats.Resize(format_count);

  if (format_count != 0) {
    RequireWsiSuccess(vkGetPhysicalDeviceSurfaceFormatsKHR(
                          physical_device_handle, surface_handle, &format_count,
                          details.formats.GetData()),
                      "surface format query");
    details.formats.Resize(format_count);
  }

  u32 present_mode_count{0};
  RequireWsiSuccess(
      vkGetPhysicalDeviceSurfacePresentModesKHR(
          physical_device_handle, surface_handle, &present_mode_count, nullptr),
      "surface present mode count query");
  details.present_modes.Resize(present_mode_count);

  if (present_mode_count != 0) {
    RequireWsiSuccess(vkGetPhysicalDeviceSurfacePresentModesKHR(
                          physical_device_handle, surface_handle,
                          &present_mode_count, details.present_modes.GetData()),
                      "surface present mode query");
    details.present_modes.Resize(present_mode_count);
  }
}

VkSurfaceFormatKHR ChooseSwapSurfaceFormat(
    const Array<VkSurfaceFormatKHR>& formats) {
  COMET_ASSERT(!formats.IsEmpty(), "vulkan_swapchain::ChooseSwapSurfaceFormat",
               "surface formats are empty");

  for (const auto& available_format : formats) {
    // TODO(m4jr0): Retrieve the "best" settings from a configuration file.
    if (available_format.format == VK_FORMAT_B8G8R8A8_SRGB &&
        available_format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      return available_format;
    }
  }

  // TODO(m4jr0): Rank the other available formats and return the best one.
  return formats[0];
}

VkPresentModeKHR ChooseSwapPresentMode(
    const Array<VkPresentModeKHR>& present_modes, bool is_vsync,
    bool is_triple_buffering) {
  if (is_vsync) {
    if (!is_triple_buffering) {
      return VK_PRESENT_MODE_FIFO_KHR;
    }

    for (const auto& present_mode : present_modes) {
      if (present_mode == VK_PRESENT_MODE_MAILBOX_KHR) {
        return present_mode;
      }
    }
  } else {
    for (const auto& present_mode : present_modes) {
      if (present_mode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
        return present_mode;
      }
    }
  }

  // Return present mode guaranteed to be available.
  return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D ChooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities,
                            platform::WindowSize current_width,
                            platform::WindowSize current_height) {
  if (capabilities.currentExtent.width != static_cast<u32>(-1)) {
    return capabilities.currentExtent;
  } else {
    VkExtent2D extent{current_width, current_height};

    extent.width = math::Clamp(extent.width, capabilities.minImageExtent.width,
                               capabilities.maxImageExtent.width);

    extent.height =
        math::Clamp(extent.height, capabilities.minImageExtent.height,
                    capabilities.maxImageExtent.height);

    return extent;
  }
}

Swapchain::Swapchain(const SwapchainDescr& descr)
    : is_vsync_{descr.is_vsync},
      is_triple_buffering_{descr.is_triple_buffering},
      window_{descr.window},
      context_{descr.context} {
  COMET_ASSERT(window_ != nullptr, "Swapchain::Swapchain", "window is null");
  COMET_ASSERT(context_ != nullptr, "Swapchain::Swapchain", "context is null");
}

Swapchain::~Swapchain() {
  COMET_ASSERT(!is_initialized_, "Swapchain::~Swapchain",
               "swapchain is still initialized");
}

void Swapchain::Initialize() {
  COMET_ASSERT(!is_initialized_, "Swapchain::Initialize",
               "swapchain is already initialized");

  images_ = Array<Image>{&allocator_};

  const auto& device{context_->GetDevice()};
  const auto physical_device_handle{device.GetPhysicalDeviceHandle()};

  SwapchainSupportDetails details{};
  details.formats = Array<VkSurfaceFormatKHR>{&allocator_};
  details.present_modes = Array<VkPresentModeKHR>{&allocator_};
  QuerySwapchainSupportDetails(physical_device_handle, *window_, details);

  extent_ = ChooseSwapExtent(details.capabilities, window_->GetWidth(),
                             window_->GetHeight());

  if (extent_.width == 0 || extent_.height == 0) {
    // The extent is flat, nothing to do.
    is_reload_needed_ = true;
    return;
  }

  if (details.formats.IsEmpty() || details.present_modes.IsEmpty()) {
    RequireWsiSuccess(VK_ERROR_INITIALIZATION_FAILED,
                      "finding a supported surface format and present mode");
  }

  const auto surface_format{ChooseSwapSurfaceFormat(details.formats)};
  const auto present_mode{ChooseSwapPresentMode(
      details.present_modes, is_vsync_, is_triple_buffering_)};
  format_ = surface_format.format;

  auto image_count{details.capabilities.minImageCount + 1};

  if (details.capabilities.maxImageCount > 0 &&
      image_count > details.capabilities.maxImageCount) {
    image_count = details.capabilities.maxImageCount;
  }

  const auto queue_family_indices{
      FindQueueFamilies(physical_device_handle, *window_)};

  const auto queue_family_unique_indices{
      GetUniqueIndices(queue_family_indices)};

  auto create_info{init::GenerateSwapchainCreateInfo(
      *window_, surface_format, extent_, present_mode, details,
      queue_family_unique_indices, image_count)};

  create_info.oldSwapchain = old_handle_;

  const auto result{vkCreateSwapchainKHR(
      device, &create_info, MemoryCallbacks::Get().GetAllocCallbacksHandle(),
      &handle_)};

  // Passing oldSwapchain retires it even if the new swapchain was not created.
  if (old_handle_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device, old_handle_,
                          MemoryCallbacks::Get().GetAllocCallbacksHandle());
    old_handle_ = VK_NULL_HANDLE;
  }

  if (result == VK_ERROR_OUT_OF_DATE_KHR) {
    handle_ = VK_NULL_HANDLE;
    is_reload_needed_ = true;
    return;
  }

  RequireWsiSuccess(result, "swapchain creation");

  if (handle_ == VK_NULL_HANDLE) {
    RequireWsiSuccess(VK_ERROR_INITIALIZATION_FAILED,
                      "obtaining a usable swapchain handle");
  }

  RequireWsiSuccess(
      vkGetSwapchainImagesKHR(device, handle_, &image_count, nullptr),
      "swapchain image count query");

  if (image_count == 0) {
    RequireWsiSuccess(VK_ERROR_INITIALIZATION_FAILED,
                      "finding swapchain images");
  }

  frame::FrameArray<VkImage> image_handles{};
  image_handles.Resize(image_count);
  RequireWsiSuccess(vkGetSwapchainImagesKHR(device, handle_, &image_count,
                                            image_handles.GetData()),
                    "swapchain image query");

  if (image_count == 0) {
    RequireWsiSuccess(VK_ERROR_INITIALIZATION_FAILED,
                      "obtaining swapchain images");
  }

  image_handles.Resize(image_count);
  images_.Reserve(image_count);

  for (const auto image_handle : image_handles) {
    Image image{};
    image.handle = image_handle;
    images_.PushLast(image);
  }

  image_data_ = {0, static_cast<ImageIndex>(image_handles.GetSize())};
  context_->BindImageData(&image_data_);

  InitializeImageViews();
  InitializeRenderSemaphores();

  InitializeColorResources();
  InitializeDepthResources();
  is_reload_needed_ = false;
  is_initialized_ = true;
}

void Swapchain::Destroy() {
  context_->UnbindImageData();
  DestroyRenderSemaphores();
  DestroyImageViews();
  DestroyDepthResources();
  DestroyColorResources();
  auto& device{context_->GetDevice()};

  if (old_handle_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device, old_handle_,
                          MemoryCallbacks::Get().GetAllocCallbacksHandle());
    old_handle_ = VK_NULL_HANDLE;
  }

  if (handle_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device, handle_,
                          MemoryCallbacks::Get().GetAllocCallbacksHandle());
    handle_ = VK_NULL_HANDLE;
  }

  is_reload_needed_ = false;
  is_vsync_ = false;
  image_data_ = {};
  format_ = VK_FORMAT_UNDEFINED;
  extent_ = {0, 0};
  window_ = nullptr;
  context_ = nullptr;
  is_initialized_ = false;
}

bool Swapchain::Reload() {
  // Retain a live swapchain while minimized so no resources are torn down
  // until a replacement is possible.
  if (window_->IsFlat()) {
    is_reload_needed_ = true;
    return false;
  }

  if (is_initialized_) {
    is_initialized_ = false;
    old_handle_ = std::exchange(handle_, VkSwapchainKHR{});
    context_->UnbindImageData();
    DestroyRenderSemaphores();
    DestroyImageViews();
    DestroyDepthResources();
    DestroyColorResources();
  }

  Initialize();
  return is_initialized_;
}

VkResult Swapchain::AcquireNextImage(VkSemaphore semaphore_handle) {
  COMET_PROFILE("Swapchain::AcquireNextImage");
  COMET_ASSERT(handle_ != VK_NULL_HANDLE, "Swapchain::AcquireNextImage",
               "swapchain handle is invalid");
  COMET_ASSERT(semaphore_handle != VK_NULL_HANDLE,
               "Swapchain::AcquireNextImage", "semaphore handle is invalid");

  const auto result{vkAcquireNextImageKHR(
      context_->GetDevice(), handle_, static_cast<u64>(-1), semaphore_handle,
      VK_NULL_HANDLE, &image_data_.image_index)};

  if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
    image_data_.render_semaphore_handle =
        render_semaphore_handles_[image_data_.image_index %
                                  render_semaphore_handles_.GetSize()];
  } else {
    image_data_.render_semaphore_handle = VK_NULL_HANDLE;
  }

  return result;
}

VkResult Swapchain::QueuePresent() {
  COMET_ASSERT(handle_ != VK_NULL_HANDLE, "Swapchain::QueuePresent",
               "swapchain handle is invalid");

  const auto present_queue_handle{
      context_->GetDevice().GetPresentQueueContext().handle};
  COMET_ASSERT(present_queue_handle != VK_NULL_HANDLE,
               "Swapchain::QueuePresent", "present queue handle is invalid");

  const auto semaphore_handle{image_data_.render_semaphore_handle};
  auto present_info{init::GeneratePresentInfo()};

  if (semaphore_handle != VK_NULL_HANDLE) {
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &semaphore_handle;
  }

  present_info.swapchainCount = 1;
  present_info.pSwapchains = &handle_;
  present_info.pImageIndices = &image_data_.image_index;
  present_info.pResults = VK_NULL_HANDLE;

  return vkQueuePresentKHR(present_queue_handle, &present_info);
}

bool Swapchain::IsPresentationAvailable() const noexcept {
  return !window_->IsFlat() && is_initialized_ && !is_reload_needed_ &&
         extent_.width > 0 && extent_.height > 0;
}

bool Swapchain::IsInitialized() const noexcept { return is_initialized_; }

VkSwapchainKHR Swapchain::GetHandle() const noexcept { return handle_; }

Swapchain::operator VkSwapchainKHR() const noexcept { return GetHandle(); }

bool Swapchain::IsReloadNeeded() const noexcept { return is_reload_needed_; }

VkFormat Swapchain::GetFormat() const noexcept { return format_; }

const VkExtent2D& Swapchain::GetExtent() const noexcept { return extent_; }

u32 Swapchain::GetImageCount() const {
  return static_cast<u32>(images_.GetSize());
}

const Array<Image>& Swapchain::GetImages() const noexcept { return images_; }

const Image& Swapchain::GetColorImage() const noexcept { return color_image_; }

const Image& Swapchain::GetDepthImage() const noexcept { return depth_image_; }

void Swapchain::InitializeImageViews() {
  COMET_ASSERT(format_ != VK_FORMAT_UNDEFINED,
               "Swapchain::InitializeImageViews",
               "swapchain format is undefined");

  const auto& device{context_->GetDevice()};

  for (auto& image : images_) {
    image.image_view_handle = GenerateImageView(device, image.handle, format_,
                                                VK_IMAGE_ASPECT_COLOR_BIT, 1);
  }
}

void Swapchain::InitializeRenderSemaphores() {
  render_semaphore_handles_ = Array<VkSemaphore>{&allocator_};
  const auto render_semaphore_count{images_.GetSize()};
  render_semaphore_handles_.Resize(render_semaphore_count);
  const auto device_handle{static_cast<VkDevice>(context_->GetDevice())};
  const auto semaphore_create_info{init::GenerateSemaphoreCreateInfo()};

  for (usize i{0}; i < render_semaphore_count; ++i) {
    COMET_CHECK_VK(
        vkCreateSemaphore(device_handle, &semaphore_create_info, VK_NULL_HANDLE,
                          &render_semaphore_handles_[i]),
        "Swapchain::InitializeRenderSemaphores",
        "render semaphore creation failed");
  }
}

void Swapchain::InitializeColorResources() {
  COMET_ASSERT(format_ != VK_FORMAT_UNDEFINED,
               "Swapchain::InitializeColorResources",
               "swapchain format is undefined");

  auto& device{context_->GetDevice()};

  if (!device.IsMsaa()) {
    return;
  }

  color_image_.allocator_handle = context_->GetAllocatorHandle();

  GenerateImage(color_image_, device, extent_.width, extent_.height, 1, 1,
                device.GetMsaaSamples(), format_, VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT |
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

  // One 1 mip level, since it is  enforces the usage of only one when
  // there are more than one sample per pixel (and we don't need mimaps
  // anyway).
  color_image_.image_view_handle = GenerateImageView(
      device, color_image_.handle, format_, VK_IMAGE_ASPECT_COLOR_BIT, 1);
}

void Swapchain::InitializeDepthResources() {
  auto& device{context_->GetDevice()};
  const auto depth_format{device.ChooseDepthFormat()};
  depth_image_.allocator_handle = context_->GetAllocatorHandle();

  GenerateImage(depth_image_, device, extent_.width, extent_.height, 1, 1,
                device.GetMsaaSamples(), depth_format, VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

  depth_image_.image_view_handle = GenerateImageView(
      device, depth_image_.handle, depth_format, VK_IMAGE_ASPECT_DEPTH_BIT, 1);
}

void Swapchain::DestroyRenderSemaphores() {
  const auto device_handle{static_cast<VkDevice>(context_->GetDevice())};

  for (const auto handle : render_semaphore_handles_) {
    if (handle != VK_NULL_HANDLE) {
      vkDestroySemaphore(device_handle, handle, VK_NULL_HANDLE);
    }
  }

  render_semaphore_handles_.Release();
}

void Swapchain::DestroyImageViews() {
  for (auto& image : images_) {
    if (image.image_view_handle == VK_NULL_HANDLE) {
      continue;
    }

    vkDestroyImageView(context_->GetDevice(), image.image_view_handle,
                       MemoryCallbacks::Get().GetAllocCallbacksHandle());
    image.image_view_handle = VK_NULL_HANDLE;
  }

  images_.Release();
}

void Swapchain::DestroyDepthResources() {
  if (depth_image_.image_view_handle != VK_NULL_HANDLE) {
    vkDestroyImageView(context_->GetDevice(), depth_image_.image_view_handle,
                       MemoryCallbacks::Get().GetAllocCallbacksHandle());
    depth_image_.image_view_handle = VK_NULL_HANDLE;
  }

  if (IsImageInitialized(depth_image_)) {
    DestroyImage(depth_image_);
  }
}

void Swapchain::DestroyColorResources() {
  if (color_image_.image_view_handle != VK_NULL_HANDLE) {
    vkDestroyImageView(context_->GetDevice(), color_image_.image_view_handle,
                       MemoryCallbacks::Get().GetAllocCallbacksHandle());
    color_image_.image_view_handle = VK_NULL_HANDLE;
  }

  if (IsImageInitialized(color_image_)) {
    DestroyImage(color_image_);
  }
}
}  // namespace vk
}  // namespace render
}  // namespace comet
