#pragma once

#include "core/math/Vec2.h"
#include "core/rules/Constants.h"

#include <cstdint>
#include <optional>

namespace tq {

using UnitId = std::uint32_t;
inline constexpr UnitId kNoUnit = 0xFFFFFFFF;

enum class Side : std::uint8_t { Ming, Jp };
enum class UnitState : std::uint8_t { Steady, Wavering, Broken, Routing, Gone };
enum class GoneReason : std::uint8_t { None, Dispersed, Fled, Withdrawn, GeneralKilled, Merged };
enum class Terrain : std::uint8_t { Open, Road, Hill, Paddy, Steep };
enum class ContactSide : std::uint8_t { Front, Flank, Rear };

// How horse carries out an attack. Auto leaves it to the riders' behaviour tree (Riders.cpp).
enum class Tactic : std::uint8_t { Auto, Line, Wedge, Circle };
// Line is every company's usual order. Horse takes the wedge to charge and the column to ride round; spears take the
// ring.
enum class Formation : std::uint8_t { Line, Wedge, Column, Ring };
// What a rider company with an attack order is doing beyond riding straight at the target.
enum class RiderAct : std::uint8_t { None, Circle, Swing, Charge };

// How blown the horses are. This is about breath, not training or good order.
enum class Wind : std::uint8_t { Fresh, Winded, Tired, Exhausted };

// What a company is there for in the breakout battle (B5). Bait gives ground toward the trap; Block holds the pass in
// the Ming rear; Press closes the ring and takes its turn attacking.
enum class AiDuty : std::uint8_t { None, Bait, Block, Press };

struct Order {
    enum class Type : std::uint8_t { Hold, Move, Attack } type = Type::Hold;
    Vec2 point{};
    std::optional<float> face;
    UnitId target = kNoUnit;
};

} // namespace tq
