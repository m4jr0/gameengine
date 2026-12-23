// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_REFLECTION_PROPERTY_COLLECTION_H_
#define COMET_CORE_REFLECTION_PROPERTY_COLLECTION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <tuple>  // >:3 Use my own.
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/reflection/property.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace reflection {
template <typename CollectionType, typename ObjectType>
struct IsPropertyCollection : false_type {};

template <typename ObjectType, typename... ValueTypes>
struct IsPropertyCollection<std::tuple<Property<ObjectType, ValueTypes>...>,
                            ObjectType> : true_type {};

template <typename CollectionType, typename ObjectType>
concept PropertyCollection =
    IsPropertyCollection<remove_cvref_t<CollectionType>,
                         ObjectType>::value;

template <PropertyDescriptor... PropertyTypes>
constexpr auto MakeProperties(const PropertyTypes&... properties) {
  return std::make_tuple(properties...);
}
}  // namespace reflection
}  // namespace comet

#endif  // COMET_CORE_REFLECTION_PROPERTY_COLLECTION_H_
