// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_ANNOTATION_H_
#define COMET_CORE_REFLECTION_ANNOTATION_H_

#include "comet/core/compiler.h"

#if defined(COMET_METADATA_GENERATION) && defined(COMET_CLANG)
#define COMET_REFLECT() [[clang::annotate("comet.reflect")]]
#define COMET_PROPERTY() [[clang::annotate("comet.property")]]
#else
#define COMET_REFLECT()
#define COMET_PROPERTY()
#endif  // defined(COMET_METADATA_GENERATION) && defined(COMET_CLANG)

#endif  // COMET_CORE_REFLECTION_ANNOTATION_H_
