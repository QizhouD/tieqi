#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tq {

struct NamedSound {
    std::string name;
    std::vector<std::int16_t> pcm;
};

// The sounds single soldiers make (V15), synthesized with fixed seeds: musket_1..3, handgun_1..2, clash_1..4,
// hit_1..3, fall_1..2, neigh_1..2, cry_1..4, and the loops hooves, melee, and wind. A file of the same name in
// assets/audio replaces any of them.
std::vector<NamedSound> synthesizeBattleSounds(unsigned sampleRate);

} // namespace tq
