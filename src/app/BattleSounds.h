#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tq {

struct NamedSound {
    std::string name;
    std::vector<std::int16_t> pcm;
};

// The sounds single soldiers make (V15), synthesized with fixed seeds: musket_1..3, handgun_1..2, clash_1..4,
// hit_1..3, fall_1..2, and the loops melee (distant blades) and wind. A file of the same name in assets/audio replaces
// any of them.
std::vector<NamedSound> synthesizeBattleSounds(unsigned sampleRate);

// Horses and voices are recordings in assets/audio (sources in its README); without the file they stay silent.
inline constexpr std::array<const char *, 14> kRecordedSounds{"neigh_1", "neigh_2", "cry_1",  "cry_2", "cry_3",
                                                              "cry_4",   "cry_5",   "cry_6",  "cry_7", "cry_8",
                                                              "cry_9",   "cry_10",  "hooves", "crowd"};

} // namespace tq
