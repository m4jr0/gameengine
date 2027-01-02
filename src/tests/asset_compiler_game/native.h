// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef WEAPON_GAME_NATIVE_H_
#define WEAPON_GAME_NATIVE_H_

#include "comet/core/serialization/string_serialization.h"

namespace game {
inline constexpr comet::usize kNameBytes{32};
using WeaponName = comet::FixedText<kNameBytes>;

// The game uses a logical u16. On disk, ranks 0 through 10 occupy one byte
// with zero reserved for corrupt or uninitialized data.
struct Rank {
  static constexpr comet::u16 kMax{10};
  comet::u16 value{0};
};
}  // namespace game

namespace comet {
namespace serialization {
template <>
struct SerializationTraits<game::Rank> {
  template <typename A>
  static bool Write(A& archive, game::Rank rank) {
    if (rank.value > game::Rank::kMax) {
      return archive.Fail(ArchiveError::InvalidValue);
    }
    return Serialize(archive, static_cast<u8>(rank.value + 1));
  }

  static bool Read(BinaryReader& reader, game::Rank& rank) {
    u8 encoded{0};
    if (!Deserialize(reader, encoded)) return false;
    if (encoded == 0 || encoded > game::Rank::kMax + 1) {
      return reader.Fail(ArchiveError::InvalidValue);
    }
    rank.value = static_cast<u16>(encoded - 1);
    return true;
  }
};
}  // namespace serialization
}  // namespace comet

#endif  // WEAPON_GAME_NATIVE_H_
