// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONSTRAINT_MESSAGE_H_
#define PRISM_SEMANTIC_CONSTRAINT_MESSAGE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "prism/validation.h"

namespace prism {
// Both the compiler and schema loader reject invalid or oversized metadata.
struct ConstraintMessage {
  std::string text{};
  std::string key{};

  [[nodiscard]] bool IsValid() const {
    if (text.size() > kMaxMessageBytes ||
        text.find_first_not_of(' ') == std::string::npos)
      return false;
    for (unsigned char c : text)
      if (c < 0x20 || c == 0x7f) return false;

    constexpr auto kKeyCharacters{
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-"};
    return key.size() <= kMaxMessageKeyBytes &&
           key.find_first_not_of(kKeyCharacters) == std::string::npos;
  }
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONSTRAINT_MESSAGE_H_
