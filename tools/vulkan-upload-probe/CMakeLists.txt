cmake_minimum_required(VERSION 3.16)
project(CometVulkanUploadProbe LANGUAGES CXX)

find_package(Vulkan REQUIRED)
add_executable(comet_vulkan_upload_probe main.cc)
target_compile_features(comet_vulkan_upload_probe PRIVATE cxx_std_20)
target_link_libraries(comet_vulkan_upload_probe PRIVATE Vulkan::Vulkan)
if(MSVC)
  target_compile_options(comet_vulkan_upload_probe PRIVATE /W4)
else()
  # Fields omitted from designated Vulkan struct initializers are zeroed.
  target_compile_options(comet_vulkan_upload_probe PRIVATE
    -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
endif()
