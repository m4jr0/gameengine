// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONSTRAINT_MESSAGE_H_
#define PRISM_SEMANTIC_CONSTRAINT_MESSAGE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "prism/ascii.h"
#include "prism/validation.h"

namespace prism {
struct ConstraintMessage {
  std::string text{};
  std::string key{};

  [[nodiscard]] bool IsValid() const { return HasValidText() && HasValidKey(); }

 private:
  [[nodiscard]] bool HasValidText() const {
    if (text.size() > kMaxMessageBytes ||
        text.find_first_not_of(' ') == std::string::npos) {
      return false;
    }

    // Allow UTF-8 bytes, but keep the diagnostic on one line.
    for (const unsigned char c : text) {
      if (ascii::IsControl(c)) return false;
    }

    return true;
  }

  [[nodiscard]] bool HasValidKey() const {
    // Localization keys are optional and can include dots and hyphens.
    if (key.size() > kMaxMessageKeyBytes) return false;

    for (const char c : key) {
      if (!ascii::IsIdentifierContinue(c) && c != '.' && c != '-') return false;
    }

    return true;
  }
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONSTRAINT_MESSAGE_H_
