// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_TOOL_METAC_METADATA_VISITOR_H_
#define COMET_TOOL_METAC_METADATA_VISITOR_H_

// External. ///////////////////////////////////////////////////////////////////
#include "clang/AST/RecursiveASTVisitor.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/essentials.h"

namespace comet {
namespace tool {
namespace metac {
class MetadataVisitor : public clang::RecursiveASTVisitor<MetadataVisitor> {
 public:
  bool VisitCXXRecordDecl(clang::CXXRecordDecl* decl);
};
}  // namespace metac
}  // namespace tool
}  // namespace comet

#endif  // COMET_TOOL_METAC_METADATA_VISITOR_H_
