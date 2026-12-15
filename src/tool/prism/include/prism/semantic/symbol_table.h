// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_SYMBOL_TABLE_H_
#define PRISM_SEMANTIC_SYMBOL_TABLE_H_

// External. ///////////////////////////////////////////////////////////////////
#include <functional>
#include <map>
#include <string>
#include <string_view>
////////////////////////////////////////////////////////////////////////////////

#include "prism/semantic/symbol.h"

namespace prism {
class SymbolTable {
 public:
  bool Register(Symbol symbol);

  [[nodiscard]] const Symbol* Find(std::string_view name) const;
  [[nodiscard]] const DeclaredType* FindType(std::string_view name) const;
  [[nodiscard]] const DeclaredConstant* FindConstant(
      std::string_view name) const;

 private:
  std::map<std::string, Symbol, std::less<>> symbols_{};
};
}  // namespace prism

#endif  // PRISM_SEMANTIC_SYMBOL_TABLE_H_
