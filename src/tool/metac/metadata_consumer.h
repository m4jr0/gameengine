// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_METAC_METADATA_CONSUMER_H_
#define COMET_TOOL_METAC_METADATA_CONSUMER_H_

// External. ///////////////////////////////////////////////////////////////////
#include "clang/AST/ASTConsumer.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"
#include "metadata_visitor.h"

namespace comet {
namespace tool {
namespace metac {
class MetadataConsumer : public clang::ASTConsumer {
 public:
  void HandleTranslationUnit(clang::ASTContext& context) override;

 private:
  MetadataVisitor visitor_{};
};
}  // namespace metac
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_METAC_METADATA_CONSUMER_H_
