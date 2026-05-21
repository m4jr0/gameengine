// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_BUILD_BUILD_DEFINE_H_
#define COMET_BUILD_BUILD_DEFINE_H_

// Retain the shared debug defaults from before the module split.
#ifdef COMET_DEBUG

// Enable each diagnostic group without redefining an enabled group.
#ifdef COMET_FULL_DEBUG_CHECKS

#ifndef COMET_DEBUG_LABELIZE_STRING_IDS
#define COMET_DEBUG_LABELIZE_STRING_IDS
#endif  // COMET_DEBUG_LABELIZE_STRING_IDS

#ifndef COMET_DEBUG_LOG_CONTEXT_PREFIX
#define COMET_DEBUG_LOG_CONTEXT_PREFIX
#endif  // COMET_DEBUG_LOG_CONTEXT_PREFIX

#ifndef COMET_DEBUG_ENTITY_CHECKS
#define COMET_DEBUG_ENTITY_CHECKS
#endif  // COMET_DEBUG_ENTITY_CHECKS

#ifndef COMET_DEBUG_RENDERING_CHECKS
#define COMET_DEBUG_RENDERING_CHECKS
#endif  // COMET_DEBUG_RENDERING_CHECKS

#ifndef COMET_DEBUG_MEMORY_CHECKS
#define COMET_DEBUG_MEMORY_CHECKS
#endif  // COMET_DEBUG_MEMORY_CHECKS

#ifndef COMET_DEBUG_TRACK_ALLOCATIONS
#define COMET_DEBUG_TRACK_ALLOCATIONS
#endif  // COMET_DEBUG_TRACK_ALLOCATIONS

#endif  // COMET_FULL_DEBUG_CHECKS

#if !defined(COMET_PROFILING) && !defined(COMET_DISABLE_PROFILING)
#define COMET_PROFILING
#endif  // !defined(COMET_PROFILING) && !defined(COMET_DISABLE_PROFILING)

#ifndef COMET_IMGUI
#define COMET_IMGUI
#endif  // COMET_IMGUI

#endif  // COMET_DEBUG

#endif  // COMET_BUILD_BUILD_DEFINE_H_
