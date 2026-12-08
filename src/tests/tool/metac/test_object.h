// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef TESTS_TOOL_METAC_TEST_OBJECT_H_
#define TESTS_TOOL_METAC_TEST_OBJECT_H_

#include "comet/core/essentials.h"
#include "comet/core/reflection/annotation.h"

namespace comet {
namespace comettests {
struct COMET_REFLECT() TestObject {
  COMET_PROPERTY()
  f32 speed{1.0f};

  COMET_PROPERTY()
  bool is_enabled{true};

  u32 internal_state{42};
};
}  // namespace comettests
}  // namespace comet

#endif  // TESTS_TOOL_METAC_TEST_OBJECT_H_
