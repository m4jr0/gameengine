// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_VALIDATION_H_
#define PRISM_VALIDATION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>
#include <variant>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
enum class ValidationRule : std::uint8_t {
  None,
  Finite,
  Minimum,
  Maximum,
  ExclusiveMinimum,
  ExclusiveMaximum,
  Nonempty,
  MaxLength,
  MaxLengthBytes,
  InvalidMeasurement,
  LessThan,
  LessEqual,
  GreaterThan,
  GreaterEqual,

  EnumMember,
  Flags,  // Only declared, non-reserved flags may be set.

  PositiveIf,  // Value > 0.
  NegativeIf,  // Value < 0.
  NonzeroIf,   // Value != 0 (excluding NaN).
  ZeroIf,      // Value == 0.
  NonemptyIf,  // Collection or text must contain something.
  RequiredIf,  // Property must be explicitly authored.
  EqualIf,     // Value must match the specified literal.
  NotEqualIf,  // Value must differ from the specified literal.
  Equal,
  NotEqual
};

[[nodiscard]] constexpr bool IsConditional(ValidationRule rule) noexcept {
  switch (rule) {
    case ValidationRule::NotEqualIf:
    case ValidationRule::EqualIf:
    case ValidationRule::PositiveIf:
    case ValidationRule::NegativeIf:
    case ValidationRule::NonzeroIf:
    case ValidationRule::ZeroIf:
    case ValidationRule::NonemptyIf:
    case ValidationRule::RequiredIf:
      return true;
    default:
      return false;
  }
}

[[nodiscard]] constexpr bool IsEqualityRule(ValidationRule rule) noexcept {
  return rule == ValidationRule::Equal ||
         rule == ValidationRule::NotEqual ||
         rule == ValidationRule::EqualIf ||
         rule == ValidationRule::NotEqualIf;
}

[[nodiscard]] constexpr bool IsPresenceRule(ValidationRule rule) noexcept {
  return rule == ValidationRule::RequiredIf;
}

[[nodiscard]] constexpr bool IsLengthRule(ValidationRule rule) noexcept {
  return rule == ValidationRule::Nonempty ||
         rule == ValidationRule::MaxLength ||
         rule == ValidationRule::MaxLengthBytes ||
         rule == ValidationRule::InvalidMeasurement ||
         rule == ValidationRule::NonemptyIf;
}

[[nodiscard]] constexpr bool RequiresSignedValue(ValidationRule rule) noexcept {
  return rule == ValidationRule::NegativeIf;
}

// Numeric constraints require an ordered value. A plain != would let NaN
// pass @nonzero and @not_equal even though it has no numeric ordering.
template <typename T, typename U>
[[nodiscard]] constexpr bool SatisfiesNotEqual(T value, U excluded) noexcept {
  if constexpr (std::is_floating_point_v<T>) {
    return value < excluded || value > excluded;
  } else {
    return value != excluded;
  }
}

// Both properties must have the same numeric type.
template <typename T>
[[nodiscard]] constexpr bool SatisfiesComparisonRule(
    ValidationRule rule, T value, T reference) noexcept {
  switch (rule) {
    case ValidationRule::LessThan:
      return value < reference;
    case ValidationRule::LessEqual:
      return value <= reference;
    case ValidationRule::GreaterThan:
      return value > reference;
    case ValidationRule::GreaterEqual:
      return value >= reference;
    default:
      return false;
  }
}

// The caller has already matched the trigger against the other property.
// Generated C++ and dynamic validation share the same predicate.
template <typename T>
[[nodiscard]] constexpr bool SatisfiesConditionalRule(
    ValidationRule rule, T value) noexcept {
  switch (rule) {
    case ValidationRule::PositiveIf:
    case ValidationRule::NonemptyIf:  // Element or byte count.
    case ValidationRule::RequiredIf:  // Authored key presence.
      return value > 0;

    case ValidationRule::NegativeIf:
      if constexpr (std::is_unsigned_v<T>) {
        return false;
      } else {
        return value < 0;
      }

    case ValidationRule::NonzeroIf:
      return SatisfiesNotEqual(value, T{0});

    case ValidationRule::ZeroIf:
      return value == 0;

    default:
      return false;
  }
}

// Preserve integer precision, including the full unsigned 64-bit range.
using ValidationNumber =
    std::variant<std::monostate, std::int64_t, std::uint64_t, float, double>;

// Authored messages are limited in bytes. Reserve one more for the null
// terminator when formatting a violation as a C string.
inline constexpr std::size_t kMaxMessageBytes{191};
inline constexpr std::size_t kValidationMessageCapacity{kMaxMessageBytes + 1};
inline constexpr std::size_t kMaxMessageKeyBytes{64};

struct Violation {
  ValidationRule rule{ValidationRule::None};

  ValidationNumber actual{};
  ValidationNumber bound{};
  ValidationNumber expected{};

  // Owned so diagnostics can outlive a dynamically loaded schema.
  char related_property[65]{};
  bool related_property_truncated{false};

  template <typename T>
  static ValidationNumber Number(T value) noexcept {
    if constexpr (std::is_enum_v<T>) {
      return Number(static_cast<std::underlying_type_t<T>>(value));
    } else if constexpr (std::is_floating_point_v<T>) {
      return value;
    } else if constexpr (std::is_signed_v<T>) {
      return static_cast<std::int64_t>(value);
    } else {
      return static_cast<std::uint64_t>(value);
    }
  }

  Violation() = default;
  template <typename T>
  Violation(ValidationRule rule, T value) noexcept
      : rule{rule}, actual{Number(value)} {}
  template <typename T, typename U>
  Violation(ValidationRule rule, T value, U limit) noexcept
      : rule{rule}, actual{Number(value)}, bound{Number(limit)} {}

  template <typename T, typename U>
  Violation(
      ValidationRule rule, T value, U limit, std::string_view other) noexcept
      : Violation{rule, value, limit} {
    constexpr auto capacity{sizeof(related_property) - 1};
    related_property_truncated = other.size() > capacity;
    other.copy(related_property, capacity);
  }

  template <typename T, typename U, typename V>
  Violation(
      ValidationRule rule, T value, U trigger, std::string_view other,
      V required) noexcept
      : Violation{rule, value, trigger, other} {
    expected = Number(required);
  }

  // Copy on failure only. A diagnostic may outlive its schema or editor
  // session.
  void SetMessage(std::string_view text, std::string_view key) noexcept {
    const auto size{text.copy(message_, kMaxMessageBytes)};
    message_[size] = '\0';
    const auto key_size{key.copy(message_key_, kMaxMessageKeyBytes)};
    message_key_[key_size] = '\0';
  }

  [[nodiscard]] std::string_view GetMessage() const noexcept {
    return message_;
  }

  [[nodiscard]] std::string_view GetMessageKey() const noexcept {
    return message_key_;
  }

  std::size_t Format(char* buffer, std::size_t capacity) const noexcept {
    if (!message_[0]) return FormatDefault(buffer, capacity);
    if (!buffer || !capacity) return 0;

    const auto text{GetMessage()};
    auto count{text.size() < capacity ? text.size() : capacity - 1};

    // Keep a truncated UTF-8 message valid.
    while (count &&
           count < text.size() &&
           (static_cast<unsigned char>(text[count]) & 0xc0) == 0x80) {
      --count;
    }

    if (count) std::memcpy(buffer, text.data(), count);
    buffer[count] = '\0';

    return count;
  }

  std::size_t FormatDefault(char* buffer, std::size_t capacity) const noexcept {
    if (!buffer || !capacity) return 0;

    std::size_t size{0};

    const auto append{[&](std::string_view text) {
      const auto remaining{capacity - 1 - size};
      const auto count{text.size() < remaining ? text.size() : remaining};
      if (count) {
        std::memcpy(buffer + size, text.data(), count);
      }

      size += count;
    }};

    const auto number{[&](const auto& value) {
      if constexpr (!std::is_same_v<
                        std::decay_t<decltype(value)>, std::monostate>) {
        char digits[64]{};
        const auto result{
            std::to_chars(digits, digits + sizeof(digits), value)};

        append({digits, static_cast<std::size_t>(result.ptr - digits)});
      }
    }};

    switch (rule) {
      case ValidationRule::None:
        break;
      case ValidationRule::Finite:
        append("expected a finite value");
        break;
      case ValidationRule::Equal:
        append("expected ");
        break;
      case ValidationRule::NotEqual:
        append("expected a value other than ");
        break;
      case ValidationRule::Minimum:
        append("expected a minimum of ");
        break;
      case ValidationRule::Maximum:
        append("expected a maximum of ");
        break;
      case ValidationRule::ExclusiveMinimum:
        append("expected a value greater than ");
        break;
      case ValidationRule::ExclusiveMaximum:
        append("expected a value less than ");
        break;
      case ValidationRule::LessThan:
        append("expected a value less than ");
        break;
      case ValidationRule::LessEqual:
        append("expected a value at most ");
        break;
      case ValidationRule::GreaterThan:
        append("expected a value greater than ");
        break;
      case ValidationRule::GreaterEqual:
        append("expected a value at least ");
        break;
      case ValidationRule::Flags:
        append("expected a valid combination of declared flags");
        break;
      case ValidationRule::EnumMember:
        append("expected a declared enum member");
        break;
      case ValidationRule::NotEqualIf:
      case ValidationRule::EqualIf:
        append(
            rule == ValidationRule::EqualIf ? "expected "
                                            : "expected a value other than ");
        std::visit(number, expected);
        append(" when ");
        break;
      case ValidationRule::PositiveIf:
        append("expected a positive value when ");
        break;
      case ValidationRule::NegativeIf:
        append("expected a negative value when ");
        break;
      case ValidationRule::NonzeroIf:
        append("expected a nonzero value when ");
        break;
      case ValidationRule::ZeroIf:
        append("expected zero when ");
        break;
      case ValidationRule::NonemptyIf:
        append("expected a nonempty value when ");
        break;
      case ValidationRule::RequiredIf:
        // Compound guards have no single trigger to display.
        append("expected an explicit field");
        if (related_property[0]) append(" when ");
        break;
      case ValidationRule::Nonempty:
        append("expected a nonempty value");
        break;
      case ValidationRule::InvalidMeasurement:
        append("could not measure the encoded value");
        break;
      case ValidationRule::MaxLengthBytes:
        append("expected max_length_bytes of ");
        break;
      case ValidationRule::MaxLength:
        append("expected max_length of ");
        break;
    }

    if (related_property[0]) {
      append(related_property);
      if (related_property_truncated) append("...");
      append(IsConditional(rule) ? " equals " : " (");
    }

    std::visit(number, bound);

    if (related_property[0] && !IsConditional(rule)) append(")");

    if (rule != ValidationRule::None &&
        rule != ValidationRule::InvalidMeasurement && !IsPresenceRule(rule)) {
      append(", got ");
      std::visit(number, actual);
    }

    buffer[size] = '\0';
    return size;
  }

 private:
  char message_[kValidationMessageCapacity]{};
  char message_key_[kMaxMessageKeyBytes + 1]{};
};

// Build the owned path backwards on failure, retaining the leaf on overflow.
class ValidationDiagnostic {
 public:
  Violation violation{};
  bool truncated{false};

  [[nodiscard]] std::string_view GetPath() const noexcept {
    return {path_ + start_, kCapacity - start_};
  }

  [[nodiscard]] std::string_view GetProperty() const noexcept {
    const auto path{GetPath()};
    const auto separator{path.rfind('.')};
    return separator == std::string_view::npos ? path
                                               : path.substr(separator + 1);
  }

  void Clear() noexcept {
    violation = {};
    truncated = false;
    start_ = kCapacity;
  }

  void Prepend(std::string_view prefix) noexcept {
    if (prefix.size() > start_) {
      truncated = true;
      prefix.remove_prefix(prefix.size() - start_);
    }

    start_ -= prefix.size();

    if (!prefix.empty()) {
      std::memcpy(path_ + start_, prefix.data(), prefix.size());
    }
  }

  void PrependIndex(std::size_t index) noexcept {
    char digits[32]{};
    const auto result{std::to_chars(digits, digits + sizeof(digits), index)};

    Prepend("]");
    Prepend({digits, static_cast<std::size_t>(result.ptr - digits)});
    Prepend("[");
  }

 private:
  static constexpr std::size_t kCapacity{256};
  std::size_t start_{kCapacity};
  char path_[kCapacity + 1]{};
};

// Generated code passes this small, non-owning context through nested calls.
struct ValidationContext {
  const char** property{nullptr};
  ValidationDiagnostic* diagnostic{nullptr};

  template <typename... Args>
  bool FailWithMessage(
      std::string_view text, std::string_view key, const char* name,
      ValidationRule rule, Args... args) const noexcept {
    Fail(name, rule, args...);

    if (diagnostic) {
      diagnostic->violation.SetMessage(text, key);
    }

    return false;
  }

  template <typename... Args>
  bool Fail(
      const char* name, ValidationRule rule, Args... args) const noexcept {
    if (property) *property = name;

    if (diagnostic) {
      diagnostic->violation = Violation{rule, args...};
      const std::string_view qualified{name};
      const auto separator{qualified.rfind('.')};

      diagnostic->Prepend(
          separator == std::string_view::npos ? qualified
                                              : qualified.substr(separator));
    }

    return false;
  }
};
}  // namespace prism

#endif  // PRISM_VALIDATION_H_
