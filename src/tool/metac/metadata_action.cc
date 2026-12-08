// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "metac_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "metadata_action.h"
////////////////////////////////////////////////////////////////////////////////

#include "metadata_consumer.h"

namespace comet {
namespace tool {
namespace metac {
std::unique_ptr<clang::ASTConsumer> MetadataAction::CreateASTConsumer(
    clang::CompilerInstance&, llvm::StringRef) {
  return std::make_unique<MetadataConsumer>();
}
}  // namespace metac
}  // namespace tool
}  // namespace comet
