// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_RESULT_H_
#define COMET_CORE_RESULT_H_

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "comet/core/type_trait.h"

namespace comet {
// Exactly one outcome, constructed inline. The explicit factories also
// distinguish success from failure when T and E are the same type.
template <typename T, typename E>
class [[nodiscard]] Result {
 private:
  using Value = conditional_t<is_same_v<T, void>, std::monostate, T>;
  using Storage = std::variant<Value, E>;

  // Changing alternatives must never leave the result without an outcome.
  // A throwing copy can be staged before a non-throwing move into storage.
  static constexpr bool kCanReplace{
      is_nothrow_move_constructible_v<Value> &&
      is_nothrow_move_constructible_v<E>};

 public:
  constexpr Result(const Result&) = default;
  constexpr Result(Result&&) = default;
  constexpr Result& operator=(const Result&)
    requires(kCanReplace)
  = default;
  constexpr Result& operator=(Result&&)
    requires(kCanReplace)
  = default;

  template <typename... Args>
    requires(
        is_constructible_v<Value, Args...> &&
        (!is_same_v<T, void> || sizeof...(Args) == 0))
  [[nodiscard]] static constexpr Result Ok(Args&&... args) {
    return Result{std::in_place_index<0>, std::forward<Args>(args)...};
  }

  template <typename... Args>
    requires(is_constructible_v<E, Args...>)
  [[nodiscard]] static constexpr Result Err(Args&&... args) {
    return Result{std::in_place_index<1>, std::forward<Args>(args)...};
  }

  [[nodiscard]] constexpr bool HasValue() const noexcept {
    return storage_.index() == 0;
  }

  [[nodiscard]] constexpr bool HasError() const noexcept {
    return storage_.index() == 1;
  }

  explicit constexpr operator bool() const noexcept { return HasValue(); }

  // Check the outcome before accessing it. Result<void, E> has no payload
  // on success, so only GetError is available for that specialization.
  [[nodiscard]] constexpr Value& GetValue() & noexcept
    requires(!is_same_v<T, void>)
  {
    COMET_ASSERT(HasValue(), "Result::GetValue", "result holds an error");
    return std::get<0>(storage_);
  }

  [[nodiscard]] constexpr const Value& GetValue() const& noexcept
    requires(!is_same_v<T, void>)
  {
    COMET_ASSERT(HasValue(), "Result::GetValue", "result holds an error");
    return std::get<0>(storage_);
  }

  [[nodiscard]] constexpr Value&& GetValue() && noexcept
    requires(!is_same_v<T, void>)
  {
    return std::move(GetValue());
  }

  [[nodiscard]] constexpr E& GetError() & noexcept {
    COMET_ASSERT(HasError(), "Result::GetError", "result holds a value");
    return std::get<1>(storage_);
  }

  [[nodiscard]] constexpr const E& GetError() const& noexcept {
    COMET_ASSERT(HasError(), "Result::GetError", "result holds a value");
    return std::get<1>(storage_);
  }

  [[nodiscard]] constexpr E&& GetError() && noexcept {
    return std::move(GetError());
  }

 private:
  template <usize Index, typename... Args>
  explicit constexpr Result(std::in_place_index_t<Index> tag, Args&&... args)
      : storage_{tag, std::forward<Args>(args)...} {}

  Storage storage_;
};
}  // namespace comet

#endif  // COMET_CORE_RESULT_H_
