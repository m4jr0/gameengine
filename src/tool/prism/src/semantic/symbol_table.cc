// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "../prism_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "prism/semantic/symbol_table.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <utility>
////////////////////////////////////////////////////////////////////////////////

namespace prism {
bool SymbolTable::Register(Symbol symbol) {
  const auto name{
      std::visit([](const auto& value) { return value.name; }, symbol)};

  PrimitiveType primitive{};

  if (name.empty() || ResolvePrimitive(name, primitive)) {
    return false;
  }

  return symbols_.emplace(name, std::move(symbol)).second;
}

const Symbol* SymbolTable::Find(std::string_view name) const {
  const auto it{symbols_.find(name)};
  return it == symbols_.end() ? nullptr : &it->second;
}

const DeclaredType* SymbolTable::FindType(std::string_view name) const {
  return std::get_if<DeclaredType>(Find(name));
}

const DeclaredConstant* SymbolTable::FindConstant(std::string_view name) const {
  return std::get_if<DeclaredConstant>(Find(name));
}
}  // namespace prism
