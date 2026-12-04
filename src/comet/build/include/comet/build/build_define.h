// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_BUILD_BUILD_DEFINE_H_
#define COMET_BUILD_BUILD_DEFINE_H_

// Retain the shared debug defaults from before the module split.
#ifdef COMET_DEBUG

#if !defined(COMET_PROFILING) && !defined(COMET_DISABLE_PROFILING)
#define COMET_PROFILING
#endif  // !defined(COMET_PROFILING) && !defined(COMET_DISABLE_PROFILING)

#ifndef COMET_IMGUI
#define COMET_IMGUI
#endif  // COMET_IMGUI

#endif  // COMET_DEBUG

#endif  // COMET_BUILD_BUILD_DEFINE_H_
