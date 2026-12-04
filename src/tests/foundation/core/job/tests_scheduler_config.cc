// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "catch2/catch_test_macros.hpp"

#include "comet/core/job/scheduler_config.h"

TEST_CASE("Scheduler keeps a fiber worker when the thread budget runs out",
          "[comet::scheduler]") {
  using comet::job::internal::ResolveFiberWorkerCount;

  REQUIRE(ResolveFiberWorkerCount(0, 2, 0, false) == 1);
  REQUIRE(ResolveFiberWorkerCount(0, 2, 0, true) == 2);
  REQUIRE(ResolveFiberWorkerCount(1, 2, 0, false) == 1);
  REQUIRE(ResolveFiberWorkerCount(2, 2, 0, true) == 2);
  REQUIRE(ResolveFiberWorkerCount(8, 2, 0, true) == 6);
  REQUIRE(ResolveFiberWorkerCount(8, 2, 1, false) == 1);
  REQUIRE(ResolveFiberWorkerCount(8, 2, 1, true) == 2);
  REQUIRE(ResolveFiberWorkerCount(0, 2, 3, true) == 3);
}
