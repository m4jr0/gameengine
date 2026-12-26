// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_DATA_RESOURCE_MODEL_MODEL_NODE_NAME_H_
#define COMET_DATA_RESOURCE_MODEL_MODEL_NODE_NAME_H_

#include "comet/core/container/array.h"
#include "comet/core/serialization/array_serialization.h"
#include "comet/core/serialization/string_serialization.h"

namespace comet {
namespace resource {
// Length-prefixed bytes without a trailing null character.
struct ModelNodeName : Array<schar> {
  using Array::operator=;
};
}  // namespace resource

namespace serialization {
template <>
struct SerializationTraits<resource::ModelNodeName>
    : SerializationTraits<Array<schar>> {};
}  // namespace serialization
}  // namespace comet

#endif  // COMET_DATA_RESOURCE_MODEL_MODEL_NODE_NAME_H_
