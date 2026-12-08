// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_METAC_METADATA_ACTION_H_
#define COMET_TOOL_METAC_METADATA_ACTION_H_

// External. ///////////////////////////////////////////////////////////////////
#include <memory>

#include "clang/Frontend/FrontendAction.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"

namespace comet {
namespace tool {
namespace metac {
class MetadataAction : public clang::ASTFrontendAction {
 public:
  std::unique_ptr<clang::ASTConsumer> CreateASTConsumer(
      clang::CompilerInstance&, llvm::StringRef) override;
};
}  // namespace metac
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_METAC_METADATA_ACTION_H_
