#pragma once

#include "core/math/Vec2.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace tq {

// The animated figures (V15). This header is shared by the game and by the offline renderer in tools/figures, so the
// two can never disagree on the layout. The renderer writes one packed sheet (assets/textures/soldiers/figures.png)
// and its index (figures.json); the game plays the clips per soldier.

enum class Figure : std::uint8_t {
    MingGuard,   // Li family retainers: heavy brigandine, plumed helmet
    MingRider,   // Liaodong cavalry
    MingGeneral, // Li Rusong
    JpSpear,     // ashigaru with a long yari
    JpGun,       // ashigaru with a matchlock
    JpSamurai,   // katana, full armour
    JpGeneral,   // mounted commander
    Horse,       // a riderless horse
    MingThrown,  // a Ming trooper thrown from the saddle (falls only)
};
inline constexpr int kFigures = 9;

enum class Clip : std::uint8_t {
    Idle,
    Walk,
    Run,        // gallop for the mounted
    AttackA,    // cut or thrust
    AttackB,    // backhand cut, or the overhead beat of a spear
    Guard,      // braced spear, raised sword, kneeling front rank of gunners taking aim
    Shoot,      // aim, fire, recoil; the mounted fire at the gallop
    ShootKneel, // the same from one knee
    Load,       // powder, ball, ramrod, priming
    Hit,        // staggered by a blow
    Rear,       // the horse rears
    FallBack,   // killed: thrown on the back; for the mounted, horse and rider go down
    FallFront,  // killed: pitches forward
    Flee,       // running without a weapon
    Sweep,      // a cut from the saddle at full gallop
};
inline constexpr int kClips = 15;

struct ClipInfo {
    int frames = 1;
    // Length in seconds of presentation time at 1x speed. Walk and Run are driven by the distance covered instead.
    float seconds = 1.f;
    bool loop = false;
    // Where in the clip the blow lands or the gun fires, 0 to 1.
    float strike = 0.5f;
};

inline constexpr std::array<ClipInfo, kClips> kClipInfo{{
    {6, 1.6f, true, 0.f},    // Idle
    {8, 0.9f, true, 0.f},    // Walk
    {8, 0.5f, true, 0.f},    // Run
    {8, 0.62f, false, 0.5f}, // AttackA
    {8, 0.68f, false, 0.5f}, // AttackB
    {4, 0.35f, false, 0.f},  // Guard
    {8, 0.9f, false, 0.38f}, // Shoot
    {8, 0.9f, false, 0.38f}, // ShootKneel
    {10, 2.6f, true, 0.f},   // Load
    {4, 0.34f, false, 0.f},  // Hit
    {8, 0.95f, false, 0.4f}, // Rear
    {10, 0.95f, false, 0.f}, // FallBack
    {10, 0.95f, false, 0.f}, // FallFront
    {8, 0.5f, true, 0.f},    // Flee
    {8, 0.6f, false, 0.5f},  // Sweep
}};

inline constexpr const ClipInfo &clipInfo(Clip clip) { return kClipInfo[static_cast<std::size_t>(clip)]; }

inline constexpr bool mountedFigure(Figure figure) {
    return figure == Figure::MingGuard || figure == Figure::MingRider || figure == Figure::MingGeneral ||
           figure == Figure::JpGeneral;
}

// Which clips a figure has. Asking for one it lacks is a bug the tests catch.
inline constexpr bool figureHasClip(Figure figure, Clip clip) {
    switch (clip) {
    case Clip::Idle:
    case Clip::Walk:
    case Clip::Run:
        return figure != Figure::MingThrown;
    case Clip::AttackA:
    case Clip::AttackB:
    case Clip::Hit:
        return figure != Figure::MingThrown && figure != Figure::Horse;
    case Clip::Guard:
        return figure == Figure::JpSpear || figure == Figure::JpSamurai || figure == Figure::JpGun;
    case Clip::Shoot:
        return figure == Figure::JpGun || figure == Figure::MingGuard || figure == Figure::MingRider ||
               figure == Figure::MingGeneral;
    case Clip::ShootKneel:
    case Clip::Load:
        return figure == Figure::JpGun;
    case Clip::Rear:
    case Clip::Sweep:
        return mountedFigure(figure);
    case Clip::FallBack:
        return figure != Figure::Horse;
    case Clip::FallFront:
        return !mountedFigure(figure) && figure != Figure::Horse;
    case Clip::Flee:
        return figure == Figure::JpSpear || figure == Figure::JpGun || figure == Figure::JpSamurai;
    }
    return false;
}

// Views: sixteen headings around the compass. The light has no left or right, so the renderer draws the nine from
// north through east to south and the game mirrors them for the other seven.
inline constexpr int kFigureHeadings = 16;
inline constexpr int kFigureViews = 9;

// Heading 0 is east, then clockwise in 22.5 degree steps (4 south, 8 west, 12 north). View 0 is north, 4 east, 8 south.
struct FigureView {
    int view = 0;
    bool mirrored = false;
};
inline constexpr FigureView figureView(int heading) {
    const int fromNorth = (heading + 4) % kFigureHeadings; // 0 north, 4 east, 8 south, 12 west
    return fromNorth <= 8 ? FigureView{fromNorth, false} : FigureView{kFigureHeadings - fromNorth, true};
}

// Drawn larger than life so single men read on a map of a whole battlefield.
inline constexpr float kFigureScale = 2.6f;
// Sheet pixels per map metre.
inline constexpr float kFigurePixelsPerMeter = 13.f;
// The view looks down at 35 degrees: ground depth and height shrink by these factors on screen.
inline constexpr float kFigureGround = 0.5736f;
inline constexpr float kFigureHeight = 0.8192f;

// Points on the figures, in map metres, for muzzle flashes and blood: ahead along the facing, and up the screen.
inline constexpr float kFootMuzzleAhead = 1.25f * kFigureScale;
inline constexpr float kFootMuzzleUp = 1.32f * kFigureScale * kFigureHeight;
inline constexpr float kKneelMuzzleUp = 0.92f * kFigureScale * kFigureHeight;
inline constexpr float kRiderMuzzleAhead = 1.45f * kFigureScale;
inline constexpr float kRiderMuzzleUp = 2.05f * kFigureScale * kFigureHeight;

} // namespace tq
