// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_OPTIONAL_H_
#define COMET_CORE_OPTIONAL_H_

// External. ///////////////////////////////////////////////////////////////////
#include <memory>
#include <optional>
#include <utility>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/type_trait.h"

namespace comet {
// Owns a value inline. Use a nullable pointer for a borrowed object.
template <typename T>
class [[nodiscard]] Optional {
 public:
  constexpr Optional() noexcept = default;
  explicit constexpr Optional(const T& value)
    requires(is_copy_constructible_v<T>)
      : value_{value} {}
  explicit constexpr Optional(T&& value)
    requires(is_move_constructible_v<T>)
      : value_{std::move(value)} {}

  [[nodiscard]] constexpr bool HasValue() const noexcept {
    return value_.has_value();
  }

  explicit constexpr operator bool() const noexcept { return HasValue(); }

  [[nodiscard]] constexpr T* TryGet() & noexcept {
    return HasValue() ? std::addressof(*value_) : nullptr;
  }

  [[nodiscard]] constexpr const T* TryGet() const& noexcept {
    return HasValue() ? std::addressof(*value_) : nullptr;
  }

  const T* TryGet() const&& = delete;

  // GetValue requires a present value. Moving it out leaves the slot occupied.
  [[nodiscard]] constexpr T& GetValue() & noexcept {
    COMET_ASSERT(HasValue(), "Optional::GetValue", "optional is empty");
    return *value_;
  }

  [[nodiscard]] constexpr const T& GetValue() const& noexcept {
    COMET_ASSERT(HasValue(), "Optional::GetValue", "optional is empty");
    return *value_;
  }

  [[nodiscard]] constexpr T&& GetValue() && noexcept {
    return std::move(GetValue());
  }

  template <typename U>
  [[nodiscard]] constexpr T GetValueOr(U&& fallback) const& {
    return value_.value_or(std::forward<U>(fallback));
  }

  template <typename U>
  [[nodiscard]] constexpr T GetValueOr(U&& fallback) && {
    return std::move(value_).value_or(std::forward<U>(fallback));
  }

  template <typename... Args>
  constexpr T& Emplace(Args&&... args) {
    return value_.emplace(std::forward<Args>(args)...);
  }

  constexpr void Reset() noexcept { value_.reset(); }

 private:
  std::optional<T> value_{};
};
}  // namespace comet

#endif  // COMET_CORE_OPTIONAL_H_
