// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_TIME_DATE_H_
#define COMET_CORE_TIME_DATE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <chrono>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"

namespace comet {
namespace time {
f64 GetNow();
u64 GetTimestampSeconds();
u64 GetTimestampMilliSeconds();
u64 GetTimestampNanoSeconds();
}  // namespace time
}  // namespace comet

#endif  // COMET_CORE_TIME_DATE_H_
