// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_data_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/data/animation/animation_id.h"
////////////////////////////////////////////////////////////////////////////////

namespace comet {
namespace animation {
AnimationClipId GenerateQualifiedAnimationClipId(CTStringView file_path,
                                                 const schar* animation_name) {
  COMET_ASSERT(animation_name != nullptr,
               "animation_id::GenerateQualifiedAnimationClipId",
               "animation name is null");
  COMET_ASSERT(!file_path.IsEmpty(),
               "animation_id::GenerateQualifiedAnimationClipId",
               "animation file path is empty");

  // The exporter and runtime must generate the same ID for the same clip.
  const auto name_length{GetLength(animation_name)};
  TString qualified_name{};
  qualified_name.Reserve(file_path.GetLength() + 1 + name_length);
  qualified_name.Append(file_path.GetCTStr(), file_path.GetLength());
  qualified_name.Append(COMET_TCHAR("|"), 1);
  qualified_name.Append(animation_name, name_length);
  return GenerateAnimationClipId(CTStringView{qualified_name});
}

AnimationClipId GenerateAnimationClipId(const schar* qualified_name) {
  COMET_ASSERT(qualified_name != nullptr,
               "animation_id::GenerateAnimationClipId",
               "animation qualified name is null");
  return AnimationClipId{COMET_STRING_ID(qualified_name)};
}

AnimationClipId GenerateAnimationClipId(const wchar* qualified_name) {
  COMET_ASSERT(qualified_name != nullptr,
               "animation_id::GenerateAnimationClipId",
               "animation qualified name is null");
  return AnimationClipId{COMET_STRING_ID(qualified_name)};
}

AnimationClipId GenerateAnimationClipId(CTStringView qualified_name) {
  COMET_ASSERT(!qualified_name.IsEmpty(),
               "animation_id::GenerateAnimationClipId",
               "animation qualified name is empty");
  return AnimationClipId{COMET_STRING_ID(qualified_name)};
}
}  // namespace animation
}  // namespace comet