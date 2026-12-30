// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_GENERATOR_CPP_CPP_HANDLERS_H_
#define PRISM_GENERATOR_CPP_CPP_HANDLERS_H_

// External. ///////////////////////////////////////////////////////////////////
#include <memory>
#include <span>
#include <string>
////////////////////////////////////////////////////////////////////////////////

#include "prism/generator/generator.h"

namespace prism {
namespace cpp_detail {
std::unique_ptr<Generator> CreateHandlerGenerator(
    std::span<const std::string> content, std::string& error);
}  // namespace cpp_detail
}  // namespace prism

#endif  // PRISM_GENERATOR_CPP_CPP_HANDLERS_H_
