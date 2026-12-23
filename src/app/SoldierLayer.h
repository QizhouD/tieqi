#pragma once

#include "app/FigureClips.h"
#include "app/SoldierTuning.h"
#include "app/Soldiers.h"
#include "core/sim/Battle.h"
#include "core/sim/Event.h"

#include <cstdint>
#include <span>
#include <vector>

namespace tq {

// Sub-steps the soldier layer takes per simulation tick. The layer advances only with the simulation, so the same
// replay gives the same soldiers at the same tick whatever the frame rate, the speed, or --freeze-at.
inline constexpr int kSoldierSubsteps = 4;
// Battlefield seconds per second the player sees at 1x. Clips play in "show" seconds.
inline constexpr float kShowRate = 8.f;

// How loose a unit's ranks are, 0 to 1. This is the one value the soldier layer takes from each unit beyond its pose.
// For now the presentation layer estimates it from the unit state; once the rules core has formation integrity
// (rules phase 2), that value replaces this estimate.
float unitLooseness(const Battle &battle, const Unit &unit, const SoldierTuning &tuning);

// The figure an ordinary soldier of a type is drawn as, and the figure of its general when the type has one.
Figure figureOf(const UnitType &type);
Figure generalFigureOf(const UnitType &type);

// A man or horse as drawn this frame.
struct SoldierPose {
    UnitId unit = kNoUnit;
    Vec2 pos{};
    float facing = 0.f;
    Side side = Side::Ming;
    SoldierKind kind = SoldierKind::Samurai;
    Figure figure = Figure::JpSamurai;
    Clip clip = Clip::Idle;
    // Where in the clip, 0 to 1.
    float moment = 0.f;
    float speed = 0.f;
    // A small lasting difference in brightness between men, and 1 to 0 as a stray leaves.
    float shade = 1.f;
    float alpha = 1.f;
};

// A fallen soldier. He falls through his clip and stays where he lies until the battle ends.
struct FallenSoldier {
    Vec2 pos{};
    Vec2 vel{};
    float facing = 0.f;
    Side side = Side::Ming;
    SoldierKind kind = SoldierKind::Samurai;
    Figure figure = Figure::JpSamurai;
    Clip clip = Clip::FallBack;
    float shade = 1.f;
    // Battlefield seconds since the fall.
    float age = 0.f;
};

// Something a single soldier did this tick, for effects and sound.
struct SoldierCue {
    enum class Type : std::uint8_t {
        Shot,    // a gun fired; pos is the shooter, dir the aim
        Ball,    // a ball struck the ground or armour near a man
        Clash,   // a blow parried
        Wound,   // a blow landed
        Death,   // a man went down
        Trample, // a horse ran someone over
        Neigh,   // a horse reared
        Drop,    // a fleeing man threw his weapon away
    } type = Type::Clash;
    Vec2 pos{};
    Vec2 dir{1.f, 0.f};
    // Height above the ground on screen, in map metres.
    float up = 0.f;
    Side side = Side::Ming;
    Figure figure = Figure::JpSamurai;
    float power = 1.f;
    // Show seconds into the tick.
    float delay = 0.f;
};

// Every soldier acts for himself (V15). He knows his place in the ranks and keeps it while nothing happens; when the
// unit is in contact he looks for an opponent, closes, strikes, parries, staggers, helps a comrade, or fills the gap
// a fallen man left; under fire he flinches; when the unit breaks he loses his nerve at his own moment and runs.
// The formation is only what these men add up to: no group-wide deformation is applied.
//
// The rules core decides how many fall and when units break. This layer only chooses who falls, and to which blow or
// ball. Presentation only: it reads the battle and never writes it, and its noise is hashed from soldier seeds, never
// drawn from tq::Rng.
class SoldierLayer {
  public:
    void reset();
    void setTuning(const SoldierTuning &tuning) { tuning_ = tuning; }
    const SoldierTuning &tuning() const { return tuning_; }

    // Call once after every Battle::step() with that step's events.
    void tick(const Battle &battle, std::span<const Event> events);

    // Soldiers and bolting strays for drawing, interpolated between the last two ticks by alpha.
    void layout(const Battle &battle, float alpha, std::vector<SoldierPose> &out) const;
    const std::vector<FallenSoldier> &bodies() const { return bodies_; }
    float bodyAlpha(const FallenSoldier &body) const;
    // What the soldiers did in the last tick.
    const std::vector<SoldierCue> &cues() const { return cues_; }

    // The unit whose soldier is nearest to a world point within radius, or kNoUnit.
    UnitId pick(const Battle &battle, Vec2 world, float radius, float alpha) const;

    // FNV-1a over every soldier and body, for determinism tests.
    std::uint64_t hash() const;
    std::size_t livingSoldiers() const { return men_.size(); }
    std::size_t soldiersOf(UnitId unit) const;
    // Soldiers with an opponent of their own right now.
    std::size_t duelling() const;
    // A unit calm for kSettleSec keeps every soldier within the clamp margin of its rules box.
    bool settled(UnitId unit) const { return unit < bands_.size() && bands_[unit].calmSec >= kSettleSec; }
    static constexpr float kSettleSec = 16.f;

  private:
    // One man. References to other men are ids, looked up through indexOf_.
    struct Man {
        std::uint32_t id = 0;
        UnitId unit = kNoUnit;
        // Place in the ranks: rank * files + file; -1 until he is given one.
        int slot = -1;
        Vec2 pos{};
        Vec2 vel{};
        Vec2 prev{};
        float facing = 0.f;
        float prevFacing = 0.f;
        Figure figure = Figure::JpSamurai;
        SoldierKind kind = SoldierKind::Samurai;
        Side side = Side::Ming;
        bool mounted = false;
        bool dead = false;
        // The clip playing; busy clips run to their end before he does anything else.
        Clip clip = Clip::Idle;
        float clock = 0.f; // show s into the clip, or its phase for gaits
        float prevClock = 0.f;
        bool busy = false;
        bool struck = false; // this clip's blow has landed
        // The fight
        std::uint32_t foe = 0;
        float seekIn = 0.f;
        float pause = 0.f;
        int blows = 0;
        float wheel = 0.f; // show s left of a rider's wheel away
        float burst = 0.f; // metres still to ride into the enemy
        float shotIn = -1.f;
        bool panicked = false;
    };
    // What the layer remembers about a unit.
    struct Band {
        bool started = false;
        int files = 0; // of the grid its men hold places in
        Vec2 threat{1.f, 0.f};
        bool hasThreat = false;
        float rallyAge = -1.f;
        // Battlefield seconds since the unit was last engaged, broken, routing, or rallying.
        float calmSec = 0.f;
        // Men the rules have killed who have not fallen on screen yet, and how long the oldest has waited (show s).
        int debt = 0;
        float debtAge = 0.f;
        // Balls in the air toward this unit: show s until they land.
        std::vector<float> balls;
        Vec2 shotFrom{};
        // How sharply a column is turning, radians per metre ridden, evened out over time.
        float bend = 0.f;
        // How far the company has come out of the fog, 0 to 1.
        float clear = 1.f;
        float wasClear = 1.f;
    };
    struct Stray {
        Vec2 pos{};
        Vec2 prev{};
        Vec2 vel{};
        float facing = 0.f;
        Figure figure = Figure::Horse;
        Clip clip = Clip::Run;
        Side side = Side::Ming;
        float phase = 0.f;
        float prevPhase = 0.f;
        float age = 0.f;
        float life = 32.f;
        float shade = 1.f;
    };
    // A unit as its men see it during one sub-step.
    struct Sight {
        const Unit *unit = nullptr;
        const UnitType *type = nullptr;
        Vec2 pos{};
        float facing = 0.f;
        Vec2 vel{};
        SoldierGrid grid;
        float loose = 0.f;
        bool engaged = false;
        bool routed = false;
        bool brace = false;
        bool takeAim = false;
        bool loading = false;
        Formation formation = Formation::Line;
        float bend = 0.f;
    };
    // Buckets of men by place, rebuilt every sub-step.
    class Neighbours {
      public:
        void build(const std::vector<Man> &men);
        template <class Visit> void near(Vec2 at, float radius, Visit visit) const;

      private:
        static constexpr float kCell = 8.f;
        int width_ = 0;
        int height_ = 0;
        std::vector<int> head_;
        std::vector<int> next_;
    };

    void apply(const Battle &battle, const Event &event, std::size_t knownUnits);
    void volley(const Battle &battle, UnitId shooters, UnitId target, bool mounted);
    void impact(const Battle &battle, const Event &event);
    void shatter(const Battle &battle, UnitId source, std::size_t knownUnits);
    void settle(const Battle &battle, const Unit &unit);
    void renumber(const Battle &battle);
    void look(const Battle &battle, float fraction);
    void substep(const Battle &battle, float fraction, float dt, float delay);
    void seekFoe(Man &man, const Sight &sight);
    Vec2 station(const Man &man, const Sight &sight, const Band &band, float seconds) const;
    void act(Man &man, const Sight &sight, float seconds, float dt, float delay);
    void strike(Man &man, Man &foe, float delay);
    void stagger(Man &man, Vec2 push);
    void kill(Man &man, Vec2 push, float delay);
    void landBalls(const Unit &unit, float show, float delay);
    void forceFalls(const Battle &battle, const Unit &unit, float delay);
    void separate();
    void holdBounds(float dt);
    void play(Man &man, Clip clip, bool busy);
    void bolt(const Man &man, Figure figure, Clip clip, Vec2 vel, float life);
    Man *find(std::uint32_t id);
    float roll(const Man &man, int salt) const;
    void cue(SoldierCue::Type type, const Man &man, Vec2 dir, float up, float power, float delay);
    Man &enlist(const Unit &unit, const UnitType &type, Vec2 pos, float facing);

    SoldierTuning tuning_;
    std::vector<Man> men_;
    std::vector<int> indexOf_{-1};
    std::vector<Band> bands_;
    std::vector<Sight> sights_;
    std::vector<int> attackers_;
    std::vector<Stray> strays_;
    std::vector<FallenSoldier> bodies_;
    std::vector<SoldierCue> cues_;
    Neighbours grid_;
    int moment_ = 0; // counts sub-steps, to vary the hashed noise
};

} // namespace tq
