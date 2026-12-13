// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include <cstdio>
#include <string_view>

#include "prism/compiler.h"

int main() {
  constexpr std::string_view source{R"(
namespace game;

struct Position {
  property f32 x = 0;
  property f32 y = 0;
}
)"};

  const auto result{prism::Compile(source)};

  for (const auto& diagnostic : result.diagnostics) {
    std::fprintf(stderr, "%s\n", diagnostic.message.c_str());
  }

  return result.Succeeded() ? 0 : 1;
}
