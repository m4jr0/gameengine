// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Expand COMET_CONFIG_KEY to declare the keys or register their labels.

// Application. //////////////////////////////////////////////////////////
COMET_CONFIG_KEY(kApplicationName, "application_name")
COMET_CONFIG_KEY(kApplicationMajorVersion, "application_major_version")
COMET_CONFIG_KEY(kApplicationMinorVersion, "application_minor_version")
COMET_CONFIG_KEY(kApplicationPatchVersion, "application_patch_version")

// Core. /////////////////////////////////////////////////////////////////
COMET_CONFIG_KEY(kCoreMsPerUpdate, "core_ms_per_update")
COMET_CONFIG_KEY(kCoreForcedFiberWorkerCount, "core_forced_fiber_worker_count")
COMET_CONFIG_KEY(kCoreForcedIOWorkerCount, "core_forced_io_worker_count")
COMET_CONFIG_KEY(kCoreLargeFiberCount, "core_large_fiber_count")
COMET_CONFIG_KEY(kCoreGiganticFiberCount, "core_gigantic_fiber_count")
COMET_CONFIG_KEY(kCoreExternalLibraryFiberCount,
                 "core_external_library_fiber_count")
COMET_CONFIG_KEY(kCoreJobCounterCount, "core_job_counter_count")
COMET_CONFIG_KEY(kCoreJobQueueCount, "core_job_queue_count")
COMET_CONFIG_KEY(kCoreIsMainThreadWorkerDisabled,
                 "core_is_main_thread_worker_disabled")
COMET_CONFIG_KEY(kCoreTaggedHeapCapacity, "core_tagged_heap_capacity")
COMET_CONFIG_KEY(kCoreFiberFrameAllocatorBaseCapacity,
                 "core_fiber_frame_allocator_base_capacity")
COMET_CONFIG_KEY(kCoreIOFrameAllocatorBaseCapacity,
                 "core_io_frame_allocator_base_capacity")
COMET_CONFIG_KEY(kCoreTStringAllocatorCapacity,
                 "core_tstring_allocator_capacity")

// Event. ////////////////////////////////////////////////////////////////
COMET_CONFIG_KEY(kEventMaxQueueSize, "event_max_queue_size")

// Common.
COMET_CONFIG_KEY(kRenderingDriver, "rendering_driver")
COMET_CONFIG_KEY(kRenderingWindowWidth, "rendering_window_width")
COMET_CONFIG_KEY(kRenderingWindowHeight, "rendering_window_height")
COMET_CONFIG_KEY(kRenderingClearColorR, "rendering_clear_color_r")
COMET_CONFIG_KEY(kRenderingClearColorG, "rendering_clear_color_g")
COMET_CONFIG_KEY(kRenderingClearColorB, "rendering_clear_color_b")
COMET_CONFIG_KEY(kRenderingClearColorA, "rendering_clear_color_a")
COMET_CONFIG_KEY(kRenderingIsVsync, "rendering_is_vsync")
COMET_CONFIG_KEY(kRenderingIsTripleBuffering, "rendering_is_triple_buffering")
COMET_CONFIG_KEY(kRenderingFpsCap, "rendering_fps_cap")
COMET_CONFIG_KEY(kRenderingAntiAliasing, "rendering_anti_aliasing")
COMET_CONFIG_KEY(kRenderingIsSamplerAnisotropy,
                 "rendering_is_sampler_anisotropy")
COMET_CONFIG_KEY(kRenderingIsSampleRateShading,
                 "rendering_is_sample_rate_shading")

// Shadows.
COMET_CONFIG_KEY(kRenderingShadowResolution, "rendering_shadow_resolution")
COMET_CONFIG_KEY(kRenderingShadowDistance, "rendering_shadow_distance")
COMET_CONFIG_KEY(kRenderingShadowCascadeCount, "rendering_shadow_cascade_count")
COMET_CONFIG_KEY(kRenderingShadowCascadeLambda,
                 "rendering_shadow_cascade_lambda")
COMET_CONFIG_KEY(kRenderingShadowBiasConstant, "rendering_shadow_bias_constant")
COMET_CONFIG_KEY(kRenderingShadowBiasSlope, "rendering_shadow_bias_slope")
COMET_CONFIG_KEY(kRenderingShadowCasterExtrusionFactor,
                 "rendering_shadow_caster_extrusion_factor")
COMET_CONFIG_KEY(kRenderingShadowReceiverPadXY,
                 "rendering_shadow_receiver_pad_xy")
COMET_CONFIG_KEY(kRenderingShadowReceiverPadZ,
                 "rendering_shadow_receiver_pad_z")
COMET_CONFIG_KEY(kRenderingShadowCascadeBlendRatio,
                 "rendering_shadow_cascade_blend_ratio")
COMET_CONFIG_KEY(kRenderingShadowPcfRadius, "rendering_shadow_pcf_radius")
COMET_CONFIG_KEY(kRenderingShadowPcfSamples, "rendering_shadow_pcf_samples")
COMET_CONFIG_KEY(kRenderingShadowDebugCascades,
                 "rendering_shadow_debug_cascades")
COMET_CONFIG_KEY(kRenderingShadowDebugSingleCascade,
                 "rendering_shadow_debug_single_cascade")
COMET_CONFIG_KEY(kRenderingShadowDisableBlending,
                 "rendering_shadow_disable_blending")

// OpenGL.
COMET_CONFIG_KEY(kRenderingOpenGlMajorVersion, "rendering_opengl_major_version")
COMET_CONFIG_KEY(kRenderingOpenGlMinorVersion, "rendering_opengl_minor_version")

// Vulkan.
COMET_CONFIG_KEY(kRenderingVulkanVariantVersion,
                 "rendering_vulkan_variant_version")
COMET_CONFIG_KEY(kRenderingVulkanMajorVersion, "rendering_vulkan_major_version")
COMET_CONFIG_KEY(kRenderingVulkanMinorVersion, "rendering_vulkan_minor_version")
COMET_CONFIG_KEY(kRenderingVulkanPatchVersion, "rendering_vulkan_patch_version")
COMET_CONFIG_KEY(kRenderingVulkanMaxFramesInFlight,
                 "rendering_vulkan_max_frames_in_flight")

// Resource. /////////////////////////////////////////////////////////////
COMET_CONFIG_KEY(kResourceRootPath, "resource_root_path")
