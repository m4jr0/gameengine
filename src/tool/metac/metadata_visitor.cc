// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "metac_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "metadata_visitor.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace tool {
namespace metac {
namespace {
bool HasAnnotation(const clang::Decl& decl, llvm::StringRef annotation) {
  for (const auto* attr : decl.specific_attrs<clang::AnnotateAttr>()) {
    if (attr->getAnnotation() == annotation) {
      return true;
    }
  }

  return false;
}
}  // namespace
bool MetadataVisitor::VisitCXXRecordDecl(clang::CXXRecordDecl* decl) {
  if (decl->isImplicit() || !decl->isThisDeclarationADefinition()) {
    return true;
  }

  if (!HasAnnotation(*decl, "comet.reflect")) {
    return true;
  }

  llvm::outs() << "Reflected type: " << decl->getQualifiedNameAsString()
               << "\n";

  auto printing_policy{decl->getASTContext().getPrintingPolicy()};

  for (const auto* field : decl->fields()) {
    if (!HasAnnotation(*field, "comet.property")) {
      continue;
    }

    llvm::outs() << "  Property: " << field->getNameAsString() << " ("
                 << field->getType().getAsString(printing_policy) << ")\n";
  }

  return true;
}
}  // namespace metac
}  // namespace tool
}  // namespace comet
