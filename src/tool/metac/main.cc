// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "metac_pch.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <cstdlib>

#include "clang/Tooling/CommonOptionsParser.h"
#include "clang/Tooling/Tooling.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/raw_ostream.h"
////////////////////////////////////////////////////////////////////////////////

#include "metadata_action.h"

int main(int argc, const char** argv) {
  llvm::cl::OptionCategory category{"Comet metadata generator"};

  auto parser{
      clang::tooling::CommonOptionsParser::create(argc, argv, category)};

  if (!parser) {
    llvm::errs() << llvm::toString(parser.takeError()) << "\n";
    return EXIT_FAILURE;
  }

  clang::tooling::ClangTool tool{parser->getCompilations(),
                                 parser->getSourcePathList()};

  return tool.run(clang::tooling::newFrontendActionFactory<
                      comet::tool::metac::MetadataAction>()
                      .get());
}
