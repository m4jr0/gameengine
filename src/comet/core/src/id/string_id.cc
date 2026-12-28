// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/id/string_id.h"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/hash/hash.h"
#include "comet/core/string/c_string.h"

#ifdef COMET_LABELIZE_STRING_IDS
// External. ///////////////////////////////////////////////////////////////////
#include <mutex>
#include <shared_mutex>
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/container/map.h"
#include "comet/core/optional.h"
#include "string_id_allocator.h"
#endif  // COMET_LABELIZE_STRING_IDS

namespace comet {
namespace stringid {
#ifdef COMET_LABELIZE_STRING_IDS
namespace {
constexpr usize kLabelArenaCapacity{2 * 1024 * 1024};

struct LabelData {
  explicit LabelData(memory::Allocator& backing_allocator)
      : arena{kLabelArenaCapacity, backing_allocator}, table{&arena} {
    arena.Initialize();
  }

  ~LabelData() {
    table.Release();
    arena.Destroy();
  }

  internal::StringIdAllocator arena;
  Map<StringId, schar*> table;
};

struct LabelState {
  std::shared_mutex mutex{};
  Optional<LabelData> data{};
};

LabelState& GetLabelState() {
  static LabelState state{};
  return state;
}

void StoreLabel(StringId id, const schar* label, usize length) {
  auto& state{GetLabelState()};
  std::unique_lock lock{state.mutex};

  auto* data{state.data.TryGet()};
  if (data == nullptr || data->table.IsContained(id)) {
    return;
  }

  auto* saved_label{data->arena.AllocateMany<schar>(length + 1)};
  Copy(saved_label, label, length);
  saved_label[length] = '\0';
  data->table.Emplace(id, saved_label);
}
}  // namespace
#endif  // COMET_LABELIZE_STRING_IDS

void InitializeLabels([[maybe_unused]] memory::Allocator& allocator) {
#ifdef COMET_LABELIZE_STRING_IDS
  auto& state{GetLabelState()};
  std::unique_lock lock{state.mutex};
  COMET_ASSERT(!state.data, "stringid::InitializeLabels",
               "labels are already initialized");
  state.data.Emplace(allocator);
#endif  // COMET_LABELIZE_STRING_IDS
}

void RegisterLabel([[maybe_unused]] StringId id,
                   [[maybe_unused]] const schar* label) {
#ifdef COMET_LABELIZE_STRING_IDS
  COMET_ASSERT(label != nullptr, "stringid::RegisterLabel", "label is null");
  StoreLabel(id, label, GetLength(label));
#endif  // COMET_LABELIZE_STRING_IDS
}

void DestroyLabels() {
#ifdef COMET_LABELIZE_STRING_IDS
  auto& state{GetLabelState()};
  std::unique_lock lock{state.mutex};
  state.data.Reset();
#endif  // COMET_LABELIZE_STRING_IDS
}

StringId StringIdHandler::Generate(const schar* str, usize length) {
  COMET_ASSERT(str != nullptr, "StringIdHandler::Generate", "string is null");
  COMET_ASSERT(length > 0, "StringIdHandler::Generate",
               "string length is zero");
  const auto string_id{HashCrC32(str, length)};

#ifdef COMET_LABELIZE_STRING_IDS
  StoreLabel(string_id, str, length);
#endif  // COMET_LABELIZE_STRING_IDS

  return string_id;
}

StringId StringIdHandler::Generate(const wchar* str, usize length) {
  COMET_ASSERT(str != nullptr, "StringIdHandler::Generate", "string is null");
  COMET_ASSERT(length > 0, "StringIdHandler::Generate",
               "string length is zero");

  constexpr usize kMaxTmpLength{1024};
  schar tmp[kMaxTmpLength]{'\0'};
  const auto tmp_len{length < kMaxTmpLength - 1 ? length : kMaxTmpLength - 1};

  Copy(tmp, str, tmp_len);
  tmp[tmp_len] = '\0';

  return Generate(tmp, tmp_len);
}

StringId StringIdHandler::Generate(const schar* str) {
  return Generate(str, GetLength(str));
}

StringId StringIdHandler::Generate(const wchar* str) {
  return Generate(str, GetLength(str));
}

// Return temporary string for debug purposes. The schar* returned SHOULD NOT be
// stored.
const schar* StringIdHandler::Labelize(StringId string_id) const {
#ifdef COMET_LABELIZE_STRING_IDS
  {
    auto& state{GetLabelState()};
    std::shared_lock lock{state.mutex};

    if (const auto* data{state.data.TryGet()}) {
      if (const auto* label{data->table.TryGet(string_id)}) {
        return *label;
      }
    }
  }
#endif  // COMET_LABELIZE_STRING_IDS

  thread_local schar placeholder[16]{'\0'};
  usize len{0};

  placeholder[0] = '?';
  ConvertToStr(string_id, placeholder + 1, 14, &len);
  placeholder[len + 1] = '?';
  placeholder[len + 2] = '\0';
  return placeholder;
}

StringIdHandler* SetHandler() {
  static StringIdHandler string_id_handler{};
  return &string_id_handler;
}
}  // namespace stringid
}  // namespace comet
