#pragma once

#include <array>
#include <cstddef>

namespace tq {

// Every parameter of the soldier layer (V15). Presentation only: none of this reaches the rules core, and none of it
// belongs in src/core/rules/Constants.h. Distances are metres; "s" are battlefield seconds unless marked "show s",
// which are seconds as the player sees them at 1x (8 battlefield seconds).
// The dev tools panel shows each field as a slider (see kSoldierSliders).
struct SoldierTuning {
    // Keeping station: how eagerly a man walks back to his place, how far he may drift before he bothers, and how
    // quickly he picks up speed.
    float stationPull = 0.7f;
    float stationSlack = 0.9f;
    float accelCavalry = 5.f;
    float accelColumn = 1.6f; // riding round in column
    float accelInfantry = 3.5f;
    // How untidy each man stands, as a fraction of the spacing, and how much further loose ranks spread.
    float untidy = 0.34f;
    float looseSpread = 0.45f;
    // Charging riders let their horses go: the fastest get this far ahead of their place, the slowest as far behind.
    float chargeEager = 6.f;
    // Impact: single riders ride into the enemy, up to this fraction of the defender's depth, slowing to this
    // fraction of their speed; men in their way are thrown aside this hard (m/s).
    float burstDepth = 0.75f;
    float burstSpeed = 0.42f;
    float trampleRadius = 2.9f;
    float trampleShove = 5.f;
    // Melee: how far a man looks for an opponent, how far he may leave his place for one, how many comrades gang up
    // on one enemy before the next man looks elsewhere, and the pause between blows (show s).
    float seekRadius = 17.f;
    float leash = 15.f;
    float gangUp = 2.f;
    float pauseMin = 0.25f;
    float pauseMax = 0.85f;
    // Share of blows that are parried when they do not kill.
    float parryShare = 0.6f;
    // A rider breaks off and wheels round after some blows.
    float wheelShare = 0.35f;
    // Deaths wait at most this long (show s) for a blow or a ball that explains them.
    float killPatience = 0.9f;
    // A volley ripples along the line for this long (show s).
    float volleyRipple = 0.55f;
    // Share of killed riders thrown from the saddle, leaving the horse to bolt.
    float unhorseShare = 0.4f;
    // Rout: how far the men scatter, as a fraction of the frontage, and how far the slow ones trail.
    float routSpread = 0.9f;
    float routStream = 1.2f;
    // Rally and merge: gather on the banner, then re-form ranks.
    float gatherSec = 4.f;
    float reformSec = 8.f;
    float gatherRadius = 6.f;
    // Extra looseness in paddies.
    float paddyLoose = 0.3f;
    // Bodies fade to bodyMinAlpha over bodyFadeSec and stay until the battle ends; the oldest go past bodyCap.
    float bodyFadeSec = 60.f;
    float bodyMinAlpha = 0.62f;
    float bodyCap = 2400.f;
    // Top speed of a man, m/s (cavalry, infantry).
    float maxSpeedCavalry = 12.f;
    float maxSpeedInfantry = 5.f;
    // Men closer than this push each other apart.
    float spacingCavalry = 3.5f;
    float spacingInfantry = 2.f;
    // A unit that is not engaged, shattering, or routing keeps its men within this fraction of its depth outside the
    // rules box.
    float clampOutside = 0.25f;
};

struct SoldierSlider {
    const char *name;
    float SoldierTuning::*field;
    float min;
    float max;
};

inline constexpr std::array<SoldierSlider, 36> kSoldierSliders{{
    {"station pull", &SoldierTuning::stationPull, 0.1f, 3.f},
    {"station slack (m)", &SoldierTuning::stationSlack, 0.f, 4.f},
    {"accel cavalry", &SoldierTuning::accelCavalry, 0.5f, 15.f},
    {"accel column", &SoldierTuning::accelColumn, 0.5f, 15.f},
    {"accel infantry", &SoldierTuning::accelInfantry, 0.5f, 15.f},
    {"untidy", &SoldierTuning::untidy, 0.f, 1.f},
    {"loose spread", &SoldierTuning::looseSpread, 0.f, 2.f},
    {"charge eager (m)", &SoldierTuning::chargeEager, 0.f, 15.f},
    {"burst depth (of defender)", &SoldierTuning::burstDepth, 0.f, 1.5f},
    {"burst speed", &SoldierTuning::burstSpeed, 0.1f, 1.f},
    {"trample radius (m)", &SoldierTuning::trampleRadius, 0.f, 6.f},
    {"trample shove (m/s)", &SoldierTuning::trampleShove, 0.f, 12.f},
    {"seek radius (m)", &SoldierTuning::seekRadius, 4.f, 40.f},
    {"leash (m)", &SoldierTuning::leash, 2.f, 40.f},
    {"gang up", &SoldierTuning::gangUp, 1.f, 6.f},
    {"pause min (show s)", &SoldierTuning::pauseMin, 0.f, 2.f},
    {"pause max (show s)", &SoldierTuning::pauseMax, 0.1f, 4.f},
    {"parry share", &SoldierTuning::parryShare, 0.f, 1.f},
    {"wheel share", &SoldierTuning::wheelShare, 0.f, 1.f},
    {"kill patience (show s)", &SoldierTuning::killPatience, 0.1f, 3.f},
    {"volley ripple (show s)", &SoldierTuning::volleyRipple, 0.f, 2.f},
    {"unhorse share", &SoldierTuning::unhorseShare, 0.f, 1.f},
    {"rout spread", &SoldierTuning::routSpread, 0.f, 3.f},
    {"rout stream", &SoldierTuning::routStream, 0.f, 6.f},
    {"gather (s)", &SoldierTuning::gatherSec, 0.f, 15.f},
    {"re-form (s)", &SoldierTuning::reformSec, 0.5f, 30.f},
    {"gather radius (m)", &SoldierTuning::gatherRadius, 1.f, 20.f},
    {"paddy loose", &SoldierTuning::paddyLoose, 0.f, 1.f},
    {"body fade (s)", &SoldierTuning::bodyFadeSec, 1.f, 240.f},
    {"body min alpha", &SoldierTuning::bodyMinAlpha, 0.f, 1.f},
    {"body cap", &SoldierTuning::bodyCap, 0.f, 6000.f},
    {"max speed cavalry (m/s)", &SoldierTuning::maxSpeedCavalry, 2.f, 30.f},
    {"max speed infantry (m/s)", &SoldierTuning::maxSpeedInfantry, 1.f, 15.f},
    {"spacing cavalry (m)", &SoldierTuning::spacingCavalry, 0.5f, 8.f},
    {"spacing infantry (m)", &SoldierTuning::spacingInfantry, 0.5f, 6.f},
    {"clamp outside (of depth)", &SoldierTuning::clampOutside, 0.f, 1.f},
}};

} // namespace tq
