#include "core/ai/Mind.h"

#include <array>

namespace tq {

bool run(const Node &node, Mind &mind) {
    switch (node.kind) {
    case Node::Kind::Leaf:
        if (!node.leaf(mind)) {
            return false;
        }
        mind.settledBy_ = node.name;
        return true;
    case Node::Kind::Select:
        for (const Node &child : node.children) {
            if (run(child, mind)) {
                return true;
            }
        }
        return false;
    case Node::Kind::Sequence:
        for (const Node &child : node.children) {
            if (!run(child, mind)) {
                return false;
            }
        }
        return true;
    }
    return false;
}

namespace {

template <bool (Mind::*Method)()> bool call(Mind &mind) { return (mind.*Method)(); }

// ---- The trees. Order is priority: read each list from the top. ------------------------------------------------

constexpr Node kEngaged = act("engaged", call<&Mind::engaged>);
constexpr Node kBlind = act("blind", call<&Mind::blind>);
constexpr Node kEntering = act("entering", call<&Mind::entering>);
constexpr Node kRegroup = act("regroup", call<&Mind::regroup>);
constexpr Node kPursue = act("pursue", call<&Mind::pursue>);
constexpr Node kRing = act("ring", call<&Mind::ring>);
constexpr Node kBrace = act("brace", call<&Mind::brace>);
constexpr Node kAssault = act("assault", call<&Mind::assault>);
constexpr Node kFallBack = act("fall back", call<&Mind::fallBack>);
constexpr Node kCounter = act("counter", call<&Mind::counter>);
constexpr Node kLead = act("lead", call<&Mind::lead>);
constexpr Node kPost = act("post", call<&Mind::post>);

constexpr std::array kPursuer{kEngaged, kBlind, kEntering, kRegroup, kPursue};
constexpr std::array kGunner{kEngaged, kBlind, kEntering, kRegroup, kBrace, kAssault, kFallBack, kPost};
constexpr std::array kSpears{kEngaged, kBlind,   kEntering, kRegroup, kRing,
                             kBrace,   kAssault, kFallBack, kCounter, kPost};
constexpr std::array kSamurai{kEngaged, kBlind, kEntering, kRegroup, kBrace, kAssault, kFallBack, kCounter, kPost};
constexpr std::array kVanLeader{kEngaged, kBlind, kEntering, kRegroup, kBrace, kAssault, kFallBack, kCounter, kLead};

constexpr Node kPursuerTree = select("pursuer", kPursuer);
constexpr Node kGunnerTree = select("gunner", kGunner);
constexpr Node kSpearTree = select("spears", kSpears);
constexpr Node kSamuraiTree = select("samurai", kSamurai);
constexpr Node kVanLeaderTree = select("vanguard general", kVanLeader);

// Horse with an attack order.
constexpr std::array kOpening{act("opening shown", call<&Mind::openingShown>), act("swing out", call<&Mind::swingOut>)};
constexpr std::array kRound{sequence("break off", kOpening), act("keep circling", call<&Mind::keepCircling>)};
constexpr std::array kCircling{act("circling?", call<&Mind::circling>), select("round", kRound)};
constexpr std::array kSwinging{act("swinging?", call<&Mind::swinging>), act("turn in", call<&Mind::turnIn>)};
constexpr std::array kStartCircle{act("circle?", call<&Mind::wantsCircle>), act("circle", call<&Mind::circle>)};
constexpr std::array kStartWedge{act("wedge?", call<&Mind::wantsWedge>), act("wedge", call<&Mind::wedge>)};
constexpr std::array kRiders{act("no target", call<&Mind::noTarget>), act("committed", call<&Mind::committed>),
                             sequence("circling", kCircling),         sequence("swinging", kSwinging),
                             act("far off", call<&Mind::farOff>),     sequence("start circling", kStartCircle),
                             sequence("form a wedge", kStartWedge),   act("line", call<&Mind::line>)};
constexpr Node kRiderTree = select("riders", kRiders);

const Node &treeOf(AiRole role) {
    switch (role) {
    case AiRole::Gunner:
        return kGunnerTree;
    case AiRole::PikeLine:
        return kSpearTree;
    case AiRole::Shock:
        return kSamuraiTree;
    case AiRole::VanGeneral:
        return kVanLeaderTree;
    case AiRole::MainGeneral:
    case AiRole::None:
        break;
    }
    return kPursuerTree;
}

} // namespace

void Mind::think() {
    const bool terrain = battle_.scenario_.ai.doctrine == AiDoctrine::Terrain;
    run(terrain ? treeOf(battle_.typeOf(unit_).ai) : kPursuerTree, *this);
}

void Mind::ride() { run(kRiderTree, *this); }

} // namespace tq
