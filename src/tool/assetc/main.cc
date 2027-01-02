// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#include "comet/tool/assetc/compiler.h"

int main(int argc, char** argv) {
  comet::tool::assetc::Compiler compiler{};
  return compiler.Run(argc, argv);
}
