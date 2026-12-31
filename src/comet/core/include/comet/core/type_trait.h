// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_TYPE_TRAITS_H_
#define COMET_CORE_TYPE_TRAITS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <type_traits>
////////////////////////////////////////////////////////////////////////////////

namespace comet {
using std::conditional_t;
using std::decay_t;
using std::enable_if_t;
using std::false_type;
using std::is_aggregate_v;
using std::is_array_v;
using std::is_base_of_v;
using std::is_constructible_v;
using std::is_convertible_v;
using std::is_copy_assignable_v;
using std::is_copy_constructible_v;
using std::is_default_constructible_v;
using std::is_destructible_v;
using std::is_enum_v;
using std::is_floating_point_v;
using std::is_fundamental_v;
using std::is_integral_v;
using std::is_move_assignable_v;
using std::is_move_constructible_v;
using std::is_nothrow_copy_assignable_v;
using std::is_nothrow_copy_constructible_v;
using std::is_nothrow_move_assignable_v;
using std::is_nothrow_move_constructible_v;
using std::is_object_v;
using std::is_pointer_v;
using std::is_same_v;
using std::is_signed_v;
using std::is_trivially_constructible_v;
using std::is_trivially_copyable_v;
using std::is_trivially_destructible_v;
using std::make_unsigned_t;
using std::remove_const_t;
using std::remove_cv_t;
using std::remove_cvref_t;
using std::true_type;
using std::underlying_type_t;
using std::unwrap_ref_decay_t;

template <typename T, typename... Rest>
struct EnforceSame {
  static_assert(std::conjunction_v<std::is_same<T, Rest>...>,
                "all elements must have the same type");
  using type = T;
};

template <typename>
inline constexpr bool always_false_v = false;

template <typename TEnum>
constexpr auto ToUnderlying(TEnum value) {
  return static_cast<underlying_type_t<TEnum>>(value);
}
}  // namespace comet

#endif  // COMET_CORE_TYPE_TRAITS_H_
