// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr uint32_t kWidth{64};
constexpr uint32_t kUploadBytes{kWidth * kWidth * 4};
constexpr VkFormat kFormat{VK_FORMAT_R8G8B8A8_SRGB};
constexpr std::array<uint8_t, 4> kPixel{255, 0, 0, 255};
constexpr char kLayer[]{"VK_LAYER_KHRONOS_validation"};

void Check(VkResult result, const char* operation) {
  if (result != VK_SUCCESS) {
    throw std::runtime_error(std::string{operation} + ": VkResult " +
                             std::to_string(result) +
                             (result == VK_ERROR_DEVICE_LOST
                                  ? " (VK_ERROR_DEVICE_LOST)" : ""));
  }
}

struct Options {
  bool mips{false};
  bool list{false};
  bool help{false};
  int device_index{-1};
};

Options Parse(int argc, char** argv) {
  Options options{};
  for (int i{1}; i < argc; ++i) {
    const std::string_view arg{argv[i]};
    if (arg == "--mips") {
      options.mips = true;
    } else if (arg == "--list") {
      options.list = true;
    } else if (arg == "--help") {
      options.help = true;
    } else if (arg == "--device" && i + 1 < argc) {
      const std::string_view index{argv[++i]};
      const auto [end, error]{std::from_chars(
          index.data(), index.data() + index.size(), options.device_index)};
      if (error != std::errc{} || end != index.data() + index.size() ||
          options.device_index < 0) {
        throw std::runtime_error("Expected a non-negative --device index");
      }
    } else {
      throw std::runtime_error("Unknown or incomplete option: " +
                               std::string{arg});
    }
  }
  return options;
}

struct Probe {
  VkInstance instance{};
  VkDebugUtilsMessengerEXT messenger{};
  VkPhysicalDevice physical{};
  VkDevice device{};
  VkQueue queue{};
  VkCommandPool pool{};
  VkFence fence{};
  VkBuffer buffer{};
  VkDeviceMemory buffer_memory{};
  VkImage image{};
  VkDeviceMemory image_memory{};
  uint8_t* pixels{};
  std::atomic_uint validation_errors{0};

  ~Probe() {
    if (device) {
      if (pixels) vkUnmapMemory(device, buffer_memory);
      vkDestroyFence(device, fence, nullptr);
      vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyImage(device, image, nullptr);
      vkFreeMemory(device, image_memory, nullptr);
      vkDestroyBuffer(device, buffer, nullptr);
      vkFreeMemory(device, buffer_memory, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (messenger) {
      const auto destroy{reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
          vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"))};
      destroy(instance, messenger, nullptr);
    }
    if (instance) vkDestroyInstance(instance, nullptr);
  }

  static VKAPI_ATTR VkBool32 VKAPI_CALL Report(
      VkDebugUtilsMessageSeverityFlagBitsEXT severity,
      VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data,
      void* user) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
      ++*static_cast<std::atomic_uint*>(user);
    }
    std::cerr << "Validation: " << data->pMessage << '\n';
    return VK_FALSE;
  }

  void CreateInstance(bool list_only) {
    const VkApplicationInfo app{.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                .pApplicationName = "Comet Vulkan upload probe",
                                .apiVersion = VK_API_VERSION_1_1};
    const VkValidationFeatureEnableEXT sync{
        VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT};
    const VkValidationFeaturesEXT validation{
        .sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT,
        .enabledValidationFeatureCount = 1, .pEnabledValidationFeatures = &sync};
    VkDebugUtilsMessengerCreateInfoEXT debug{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .pNext = &validation,
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = Report, .pUserData = &validation_errors};
    const char* layer{kLayer};
    const char* extensions[]{VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
                             VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME};
    const VkInstanceCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = list_only ? nullptr : &debug, .pApplicationInfo = &app,
        .enabledLayerCount = list_only ? 0u : 1u,
        .ppEnabledLayerNames = list_only ? nullptr : &layer,
        .enabledExtensionCount = list_only ? 0u : 2u,
        .ppEnabledExtensionNames = list_only ? nullptr : extensions};
    const auto result{vkCreateInstance(&info, nullptr, &instance)};
    if (!list_only && result == VK_ERROR_LAYER_NOT_PRESENT) {
      throw std::runtime_error("Install VK_LAYER_KHRONOS_validation first");
    }
    Check(result, "vkCreateInstance");
    if (list_only) return;
    debug.pNext = nullptr;
    const auto create{reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"))};
    if (!create) throw std::runtime_error("Debug utils unavailable");
    Check(create(instance, &debug, nullptr, &messenger),
          "vkCreateDebugUtilsMessengerEXT");
    std::cout << "Synchronization validation enabled\n";
  }

  bool SelectDevice(const Options& options) {
    uint32_t count{};
    Check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Enumerate devices");
    std::vector<VkPhysicalDevice> devices(count);
    Check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Enumerate devices");
    for (uint32_t i{0}; i < count; ++i) {
      VkPhysicalDeviceProperties properties{};
      vkGetPhysicalDeviceProperties(devices[i], &properties);
      const bool cpu{properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU};
      std::cout << i << ": " << properties.deviceName
                << (cpu ? " (CPU Vulkan)" : " (non-CPU Vulkan)") << '\n';
      if (!options.list &&
          (options.device_index == static_cast<int>(i) ||
           (options.device_index < 0 && cpu && !physical))) {
        physical = devices[i];
      }
    }
    if (options.list) return false;
    if (!physical) {
      throw std::runtime_error(options.device_index < 0
                                   ? "No CPU Vulkan device; no GPU work submitted"
                                   : "Selected device index is unavailable");
    }
    VkPhysicalDeviceProperties selected{};
    vkGetPhysicalDeviceProperties(physical, &selected);
    std::cout << "Selected: " << selected.deviceName << '\n';
    return true;
  }

  void CreateDevice() {
    uint32_t count{};
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    uint32_t index{};
    while (index < count &&
           !(families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++index;
    if (index == count) throw std::runtime_error("No graphics queue");
    const float priority{1.0f};
    const VkDeviceQueueCreateInfo q{
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = index, .queueCount = 1, .pQueuePriorities = &priority};
    const VkDeviceCreateInfo info{.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                                  .queueCreateInfoCount = 1, .pQueueCreateInfos = &q};
    Check(vkCreateDevice(physical, &info, nullptr, &device), "vkCreateDevice");
    vkGetDeviceQueue(device, index, 0, &queue);
    const VkCommandPoolCreateInfo p{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                    .queueFamilyIndex = index};
    Check(vkCreateCommandPool(device, &p, nullptr, &pool), "vkCreateCommandPool");
    const VkFenceCreateInfo f{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    Check(vkCreateFence(device, &f, nullptr, &fence), "vkCreateFence");
  }

  void Allocate(const VkMemoryRequirements& requirements,
                VkMemoryPropertyFlags flags, VkDeviceMemory& memory) const {
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(physical, &properties);
    for (uint32_t type{0}; type < properties.memoryTypeCount; ++type) {
      if (!(requirements.memoryTypeBits & (1u << type)) ||
          (properties.memoryTypes[type].propertyFlags & flags) != flags) continue;
      const VkMemoryAllocateInfo info{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                      .allocationSize = requirements.size,
                                      .memoryTypeIndex = type};
      Check(vkAllocateMemory(device, &info, nullptr, &memory), "vkAllocateMemory");
      return;
    }
    throw std::runtime_error("No suitable memory type");
  }

  void AllocateResources(uint32_t levels) {
    VkFormatProperties format{};
    vkGetPhysicalDeviceFormatProperties(physical, kFormat, &format);
    if (levels > 1) {
      const auto features{VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                          VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT};
      if ((format.optimalTilingFeatures & features) != features) {
        throw std::runtime_error("Linear sRGB blits unsupported");
      }
    }
    const VkBufferCreateInfo b{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                               .size = 2 * kUploadBytes,
                               .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                        VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    Check(vkCreateBuffer(device, &b, nullptr, &buffer), "vkCreateBuffer");
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, buffer, &requirements);
    Allocate(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffer_memory);
    Check(vkBindBufferMemory(device, buffer, buffer_memory, 0), "vkBindBufferMemory");
    void* mapping{};
    Check(vkMapMemory(device, buffer_memory, 0, VK_WHOLE_SIZE, 0, &mapping), "vkMapMemory");
    pixels = static_cast<uint8_t*>(mapping);
    std::fill_n(pixels, 2 * kUploadBytes, 0);
    for (uint32_t i{0}; i < kUploadBytes; i += 4) {
      std::copy(kPixel.begin(), kPixel.end(), pixels + i);
    }
    const VkImageCreateInfo im{
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D, .format = kFormat, .extent = {kWidth, kWidth, 1},
        .mipLevels = levels, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
    Check(vkCreateImage(device, &im, nullptr, &image), "vkCreateImage");
    vkGetImageMemoryRequirements(device, image, &requirements);
    Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, image_memory);
    Check(vkBindImageMemory(device, image, image_memory, 0), "vkBindImageMemory");
  }

  void Transition(VkCommandBuffer cmd, uint32_t level, uint32_t count,
                  VkImageLayout old_layout, VkImageLayout new_layout,
                  VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage,
                  VkAccessFlags src_access, VkAccessFlags dst_access) const {
    const VkImageMemoryBarrier barrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = src_access, .dstAccessMask = dst_access,
        .oldLayout = old_layout, .newLayout = new_layout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = image,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, count, 0, 1}};
    vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr,
                         1, &barrier);
  }

  void Upload(uint32_t levels) const {
    const VkCommandBufferAllocateInfo alloc{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
    VkCommandBuffer cmd{};
    Check(vkAllocateCommandBuffers(device, &alloc, &cmd), "vkAllocateCommandBuffers");
    const VkCommandBufferBeginInfo begin{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                         .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    Check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");
    constexpr auto dst{VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL};
    constexpr auto src{VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    constexpr auto transfer{VK_PIPELINE_STAGE_TRANSFER_BIT};
    constexpr auto write{VK_ACCESS_TRANSFER_WRITE_BIT};
    constexpr auto read{VK_ACCESS_TRANSFER_READ_BIT};
    constexpr auto shader{VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    constexpr auto fragment{VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT};
    constexpr auto shader_read{VK_ACCESS_SHADER_READ_BIT};

    Transition(cmd, 0, levels, VK_IMAGE_LAYOUT_UNDEFINED, dst,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer, 0, write);
    const VkBufferImageCopy copy{.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                 .imageExtent = {kWidth, kWidth, 1}};
    vkCmdCopyBufferToImage(cmd, buffer, image, dst, 1, &copy);

    auto extent{static_cast<int32_t>(kWidth)};
    for (uint32_t level{1}; level < levels; ++level) {
      Transition(cmd, level - 1, 1, dst, src, transfer, transfer, write, read);
      const int32_t next{extent / 2};
      const VkImageBlit blit{.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1},
                             .srcOffsets = {{}, {extent, extent, 1}},
                             .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1},
                             .dstOffsets = {{}, {next, next, 1}}};
      vkCmdBlitImage(cmd, image, src, image, dst, 1, &blit, VK_FILTER_LINEAR);
      Transition(cmd, level - 1, 1, src, shader, transfer, fragment, read, shader_read);
      extent = next;
    }

    Transition(cmd, levels - 1, 1, dst, shader, transfer, fragment, write, shader_read);
    Submit(cmd, "Texture upload");

    Check(vkResetFences(device, 1, &fence), "vkResetFences");
    // A second submission keeps the upload path separate from its verification.
    VkCommandBuffer verify{};
    Check(vkAllocateCommandBuffers(device, &alloc, &verify), "vkAllocateCommandBuffers");
    Check(vkBeginCommandBuffer(verify, &begin), "vkBeginCommandBuffer");
    Transition(verify, levels - 1, 1, shader, src, transfer, transfer, write, read);
    const auto width{static_cast<uint32_t>(extent)};
    const VkBufferImageCopy to_host{
        .bufferOffset = kUploadBytes,
        .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, levels - 1, 0, 1},
        .imageExtent = {width, width, 1}};
    vkCmdCopyImageToBuffer(verify, image, src, buffer, 1, &to_host);
    const VkMemoryBarrier host{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                                .srcAccessMask = write, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(verify, transfer, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                         &host, 0, nullptr, 0, nullptr);
    Submit(verify, "Texture readback");
    for (uint32_t i{0}; i < width * width * 4; ++i) {
      if (pixels[kUploadBytes + i] != kPixel[i % 4]) {
        throw std::runtime_error("Readback pixels do not match");
      }
    }
  }

  void Submit(VkCommandBuffer cmd, const char* label) const {
    Check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    const VkSubmitInfo submit{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                              .commandBufferCount = 1, .pCommandBuffers = &cmd};
    std::cout << label << ": submitting\n";
    Check(vkQueueSubmit(queue, 1, &submit, fence), "vkQueueSubmit");
    std::cout << label << ": waiting for fence\n";
    const auto result{vkWaitForFences(device, 1, &fence, VK_TRUE, 5'000'000'000ULL)};
    if (result == VK_TIMEOUT) {
      // Work may still be pending; do not destroy in-use Vulkan objects.
      std::cerr << label << ": fence timed out after five seconds\n";
      std::_Exit(EXIT_FAILURE);
    }
    Check(result, "vkWaitForFences");
    std::cout << label << ": fence signaled\n";
  }
};
}  // namespace

int main(int argc, char** argv) {
  std::cout << std::unitbuf;
  try {
    const auto options{Parse(argc, argv)};
    if (options.help) {
      std::cout << "Usage: comet_vulkan_upload_probe [--list | "
                   "[--device INDEX] [--mips]]\n"
                   "Without an explicit device, runs on CPU Vulkan only.\n";
      return EXIT_SUCCESS;
    }
    Probe probe{};
    probe.CreateInstance(options.list);
    if (!probe.SelectDevice(options)) return EXIT_SUCCESS;
    probe.CreateDevice();
    const uint32_t levels{options.mips ? 7u : 1u};
    std::cout << "Uploading 64x64 RGBA8 sRGB, mip levels: " << levels << '\n';
    probe.AllocateResources(levels);
    probe.Upload(levels);
    if (probe.validation_errors != 0) {
      throw std::runtime_error("Validation reported errors");
    }
    std::cout << "PASS: pixels match; no validation errors\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
