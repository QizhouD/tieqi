#pragma once

#include "core/ai/Tree.h"
#include "core/sim/Battle.h"

#include <span>

namespace tq {

// One unit at one think: what it sees, and the questions and actions its behaviour tree is built from. The trees are
// at the end of Mind.cpp. Actions only give orders and set the stance; moving, charging, and fighting stay in Battle.
class Mind {
  public:
    Mind(Battle &battle, Unit &unit, std::span<const UnitId> ming, std::span<const UnitId> japanese)
        : battle_(battle), unit_(unit), ming_(ming), japanese_(japanese) {}

    // The Japanese side, and the Ming riders carrying out an attack order.
    void think();
    void ride();

    // The leaf that settled the last walk, for the dev tools and tests.
    const char *settledBy() const { return settledBy_; }

    // ---- Mind.cpp: shared by the Japanese side
    bool blind();    // no Ming unit left to see
    bool engaged();  // in contact: the melee rules have it
    bool entering(); // still marching onto the map
    bool regroup();  // a remnant looks for the others of its company
    bool pursue();   // the prototype's AI (Ai.cpp)

    // ---- Ground.cpp: the terrain doctrine
    bool ring();
    bool brace();
    bool assault();
    bool fallBack();
    bool counter();
    bool lead();
    bool post();

    // ---- Siege.cpp: the breakout battle
    bool giveGround();
    bool press();

    // ---- Riders.cpp: how horse carries out an attack order
    bool noTarget();
    bool committed();
    bool circling();
    bool openingShown();
    bool swingOut();
    bool keepCircling();
    bool swinging();
    bool turnIn();
    bool farOff();
    bool wantsCircle();
    bool circle();
    bool wantsWedge();
    bool wedge();
    bool line();

  private:
    friend bool run(const Node &node, Mind &mind);

    const Unit &target() const;
    bool targetOpen() const;
    bool spearsTurnInTime() const;
    void drawOff();

    Battle &battle_;
    Unit &unit_;
    std::span<const UnitId> ming_;
    std::span<const UnitId> japanese_;
    const Unit *near_ = nullptr;
    float nearDistance_ = 0.f;
    const char *settledBy_ = "";
};

} // namespace tq
