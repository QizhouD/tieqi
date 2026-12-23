#include "app/SoldierLayer.h"

#include "app/Fog.h"
#include "app/Pieces.h"
#include "core/math/Geometry.h"
#include "core/rules/Constants.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace tq {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTickShow = kTickSeconds / kShowRate;
// A column wheels no tighter than this (radians per metre), and takes up a turn over several ticks.
constexpr float kSharpestBend = 0.045f;
// A company takes this share of the way out of the mist, or back into it, each tick.
constexpr float kFogEase = 0.25f;
constexpr float kBendEase = 0.2f;
// How fast a man and a horse turn, radians per battlefield second.
constexpr float kTurnFoot = 2.6f;
constexpr float kTurnHorse = 1.9f;
// Metres covered by one cycle of each gait. Longer than life, because battlefield time runs fast.
constexpr float kStrideWalkFoot = 4.8f;
constexpr float kStrideRunFoot = 8.5f;
constexpr float kStrideWalkHorse = 9.f;
constexpr float kStrideRunHorse = 19.f;
// Above these speeds (m/s) a walk becomes a run.
constexpr float kRunFoot = 1.75f;
constexpr float kRunHorse = 2.6f;
constexpr float kMovingSpeed = 0.22f;
// Reach of a blow, metres between the two men.
constexpr float kReachSword = 3.3f;
constexpr float kReachSpear = 5.6f;
constexpr float kReachRider = 4.2f;
// Ranks that fire in a volley, and that brace against horses.
constexpr int kFiringRanks = 3;
constexpr int kBracedRanks = 2;
constexpr float kBraceMeters = 130.f;

Vec2 headingOf(float facing) { return {std::cos(facing), std::sin(facing)}; }

Vec2 rotated(Vec2 origin, float facing, Vec2 local) {
    const Vec2 f = headingOf(facing);
    return {origin.x + local.x * f.x - local.y * f.y, origin.y + local.x * f.y + local.y * f.x};
}

Vec2 toLocal(Vec2 world, Vec2 origin, float facing) {
    const Vec2 d = world - origin;
    const Vec2 f = headingOf(facing);
    return {d.x * f.x + d.y * f.y, -d.x * f.y + d.y * f.x};
}

float length(Vec2 v) { return std::hypot(v.x, v.y); }

Vec2 normalized(Vec2 v, Vec2 fallback) {
    const float l = length(v);
    return l > 1e-5f ? Vec2{v.x / l, v.y / l} : fallback;
}

Vec2 capped(Vec2 v, float most) {
    const float l = length(v);
    return l > most && l > 1e-6f ? v * (most / l) : v;
}

float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

bool routedState(UnitState state) { return state == UnitState::Broken || state == UnitState::Routing; }

// Noise that changes smoothly every `period` battlefield seconds, 0 to 1.
float drift(std::uint32_t seed, int salt, float seconds, float period) {
    const float t = seconds / period;
    const float base = std::floor(t);
    const int step = static_cast<int>(base);
    const float a = soldierNoise(seed, step, salt);
    const float b = soldierNoise(seed, step + 1, salt);
    return a + (b - a) * smooth(t - base);
}

void mixBits(std::uint64_t &hash, float value) {
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
    for (int byte = 0; byte < 4; ++byte) {
        hash ^= (bits >> (byte * 8)) & 0xffu;
        hash *= 1099511628211ull;
    }
}

float reachOf(Figure figure) {
    if (mountedFigure(figure)) {
        return kReachRider;
    }
    return figure == Figure::JpSpear ? kReachSpear : kReachSword;
}

// How high on the screen a blow lands.
float chestOf(bool mounted) { return (mounted ? 1.7f : 1.1f) * kFigureScale * kFigureHeight; }

bool gait(Clip clip) { return clip == Clip::Walk || clip == Clip::Run || clip == Clip::Flee; }

} // namespace

float unitLooseness(const Battle &battle, const Unit &unit, const SoldierTuning &tuning) {
    float loose = 0.f;
    switch (unit.state) {
    case UnitState::Steady:
        break;
    case UnitState::Wavering:
        loose = 0.45f;
        break;
    case UnitState::Broken:
        loose = 0.6f;
        break;
    case UnitState::Routing:
        loose = 1.f;
        break;
    case UnitState::Gone:
        return 0.f;
    }
    if (!unit.contacts.empty()) {
        loose = std::max(loose, 0.3f);
    }
    if (unit.charging) {
        loose = std::max(loose, 0.2f);
    }
    loose += tuning.paddyLoose * battle.groundOf(unit).paddy;
    return std::clamp(loose, 0.f, 1.f);
}

Figure figureOf(const UnitType &type) {
    if (type.cls == UnitClass::Cavalry) {
        return type.elite || type.general ? Figure::MingGuard : Figure::MingRider;
    }
    if (type.range > 0.f) {
        return Figure::JpGun;
    }
    return type.pike ? Figure::JpSpear : Figure::JpSamurai;
}

Figure generalFigureOf(const UnitType &type) {
    return type.side == Side::Ming ? Figure::MingGeneral : Figure::JpGeneral;
}

// ---- Neighbours -----------------------------------------------------------------------------------------------

void SoldierLayer::Neighbours::build(const std::vector<Man> &men) {
    float right = 0.f;
    float bottom = 0.f;
    for (const Man &man : men) {
        right = std::max(right, man.pos.x);
        bottom = std::max(bottom, man.pos.y);
    }
    width_ = static_cast<int>(std::min(right, 8000.f) / kCell) + 1;
    height_ = static_cast<int>(std::min(bottom, 8000.f) / kCell) + 1;
    head_.assign(static_cast<std::size_t>(width_ * height_), -1);
    next_.assign(men.size(), -1);
    // Backwards, so each bucket lists men in ascending order.
    for (std::size_t n = men.size(); n-- > 0;) {
        if (men[n].dead) {
            continue;
        }
        const int cx = std::clamp(static_cast<int>(men[n].pos.x / kCell), 0, width_ - 1);
        const int cy = std::clamp(static_cast<int>(men[n].pos.y / kCell), 0, height_ - 1);
        int &head = head_[static_cast<std::size_t>(cy * width_ + cx)];
        next_[n] = head;
        head = static_cast<int>(n);
    }
}

template <class Visit> void SoldierLayer::Neighbours::near(Vec2 at, float radius, Visit visit) const {
    if (head_.empty()) {
        return;
    }
    const auto cell = [](float value, int count) {
        return std::clamp(static_cast<int>(std::floor(value / kCell)), 0, count - 1);
    };
    const int x0 = cell(at.x - radius, width_);
    const int x1 = cell(at.x + radius, width_);
    const int y0 = cell(at.y - radius, height_);
    const int y1 = cell(at.y + radius, height_);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            for (int j = head_[static_cast<std::size_t>(y * width_ + x)]; j >= 0;
                 j = next_[static_cast<std::size_t>(j)]) {
                visit(static_cast<std::size_t>(j));
            }
        }
    }
}

// ---- Small helpers --------------------------------------------------------------------------------------------

void SoldierLayer::reset() {
    men_.clear();
    indexOf_.assign(1, -1);
    bands_.clear();
    sights_.clear();
    attackers_.clear();
    strays_.clear();
    bodies_.clear();
    cues_.clear();
    moment_ = 0;
}

SoldierLayer::Man *SoldierLayer::find(std::uint32_t id) {
    const int index = id < indexOf_.size() ? indexOf_[id] : -1;
    if (index < 0 || men_[static_cast<std::size_t>(index)].dead) {
        return nullptr;
    }
    return &men_[static_cast<std::size_t>(index)];
}

float SoldierLayer::roll(const Man &man, int salt) const { return soldierNoise(man.id, moment_, salt); }

void SoldierLayer::cue(SoldierCue::Type type, const Man &man, Vec2 dir, float up, float power, float delay) {
    SoldierCue cue;
    cue.type = type;
    cue.pos = man.pos;
    cue.dir = dir;
    cue.up = up;
    cue.side = man.side;
    cue.figure = man.figure;
    cue.power = power;
    cue.delay = delay;
    cues_.push_back(cue);
}

SoldierLayer::Man &SoldierLayer::enlist(const Unit &unit, const UnitType &type, Vec2 pos, float facing) {
    Man man;
    man.id = static_cast<std::uint32_t>(indexOf_.size());
    man.unit = unit.id;
    man.pos = man.prev = pos;
    man.facing = man.prevFacing = facing;
    man.figure = figureOf(type);
    man.kind = soldierKind(type);
    man.side = unit.side;
    man.mounted = mountedFigure(man.figure);
    // Nobody moves in step.
    man.clock = man.prevClock = soldierNoise(man.id, 0, 3);
    indexOf_.push_back(static_cast<int>(men_.size()));
    men_.push_back(man);
    return men_.back();
}

void SoldierLayer::play(Man &man, Clip clip, bool busy) {
    if (!figureHasClip(man.figure, clip)) {
        clip = Clip::Idle;
        busy = false;
    }
    if (man.clip != clip || busy) {
        // A gait keeps its phase when a walk becomes a run.
        if (!(gait(man.clip) && gait(clip))) {
            man.clock = man.prevClock = gait(clip) || clip == Clip::Idle || clip == Clip::Load ? roll(man, 41) : 0.f;
        }
        man.clip = clip;
    }
    man.busy = busy;
    man.struck = false;
}

void SoldierLayer::bolt(const Man &man, Figure figure, Clip clip, Vec2 vel, float life) {
    Stray stray;
    stray.pos = man.pos;
    stray.prev = man.prev;
    stray.vel = vel;
    stray.facing = std::atan2(vel.y, vel.x);
    stray.figure = figure;
    stray.clip = clip;
    stray.side = man.side;
    stray.phase = stray.prevPhase = man.clock - std::floor(man.clock);
    stray.life = life;
    stray.shade = 0.92f + 0.16f * soldierNoise(man.id, 0, 21);
    strays_.push_back(stray);
}

float SoldierLayer::bodyAlpha(const FallenSoldier &body) const {
    const float fade = tuning_.bodyFadeSec > 0.f ? std::clamp(body.age / tuning_.bodyFadeSec, 0.f, 1.f) : 1.f;
    return 1.f - (1.f - tuning_.bodyMinAlpha) * fade;
}

// ---- Events ---------------------------------------------------------------------------------------------------

void SoldierLayer::apply(const Battle &battle, const Event &event, std::size_t knownUnits) {
    const std::size_t count = battle.units().size();
    const auto valid = [&](UnitId id) { return id != kNoUnit && id < count; };
    switch (event.type) {
    case Event::Type::Impact:
        if (valid(event.a) && valid(event.b)) {
            impact(battle, event);
        }
        break;
    case Event::Type::TeppoVolley:
    case Event::Type::ThreeEyedVolley:
        if (valid(event.a) && valid(event.b)) {
            volley(battle, event.a, event.b, event.type == Event::Type::ThreeEyedVolley);
        }
        break;
    case Event::Type::Shattered:
        if (valid(event.a)) {
            shatter(battle, event.a, knownUnits);
        }
        break;
    case Event::Type::Split:
        if (valid(event.a) && valid(event.b)) {
            const Unit &unit = battle.unit(event.a);
            bands_[event.b].started = true;
            for (Man &man : men_) {
                if (man.unit == event.a && toLocal(man.pos, unit.pos, unit.facing).y > 0.f) {
                    man.unit = event.b;
                    man.slot = -1;
                }
            }
        }
        break;
    case Event::Type::Merged:
        if (valid(event.a) && valid(event.b) && event.a != event.b) {
            for (Man &man : men_) {
                if (man.unit == event.b) {
                    man.unit = event.a;
                    man.slot = -1;
                    man.panicked = false;
                }
            }
            bands_[event.a].started = true;
            bands_[event.a].rallyAge = 0.f;
        }
        break;
    case Event::Type::Rallied:
        if (valid(event.a)) {
            bands_[event.a].rallyAge = 0.f;
        }
        break;
    default:
        break;
    }
}

// Each man in the firing ranks shoots when his own match drops, rippling along the line.
void SoldierLayer::volley(const Battle &battle, UnitId shooters, UnitId target, bool mounted) {
    const Unit &from = battle.unit(shooters);
    const Unit &to = battle.unit(target);
    const SoldierGrid grid = soldierGrid(battle.typeOf(from), from);
    if (from.formation == Formation::Column) {
        bands_[shooters].threat = to.pos - from.pos;
        bands_[shooters].hasThreat = true;
    }
    Band &hit = bands_[target];
    hit.threat = from.pos - to.pos;
    hit.hasThreat = true;
    hit.shotFrom = from.pos;
    // Riders in column all have a clear shot at what they ride round.
    const int ranks = from.formation == Formation::Column ? grid.ranks : mounted ? 2 : kFiringRanks;
    const bool fromLeft = soldierNoise(shooters, static_cast<int>(battle.tick()), 51) < 0.5f;
    for (Man &man : men_) {
        if (man.unit != shooters || man.dead || man.slot / std::max(1, grid.files) >= ranks) {
            continue;
        }
        float along =
            grid.files > 1 ? static_cast<float>(man.slot % grid.files) / static_cast<float>(grid.files - 1) : 0.f;
        along = fromLeft ? along : 1.f - along;
        man.shotIn = tuning_.volleyRipple * (0.6f * along + 0.4f * roll(man, 52));
        hit.balls.push_back(man.shotIn + clipInfo(Clip::Shoot).strike * clipInfo(Clip::Shoot).seconds * 0.35f + 0.06f);
    }
    std::sort(hit.balls.begin(), hit.balls.end());
}

// The unit does not bend. Single riders of its leading ranks drive on, each as deep as his own horse and nerve take
// him; against a pike wall most horses refuse.
void SoldierLayer::impact(const Battle &battle, const Event &event) {
    const Unit &attacker = battle.unit(event.a);
    const Unit &defender = battle.unit(event.b);
    bands_[event.b].threat = attacker.pos - defender.pos;
    bands_[event.b].hasThreat = true;
    bands_[event.a].threat = defender.pos - attacker.pos;
    bands_[event.a].hasThreat = true;
    const SoldierGrid grid = soldierGrid(battle.typeOf(attacker), attacker);
    const bool pike = (event.flags & kPikeFront) != 0;
    const float strength = std::clamp(event.value / 1.9f, 0.35f, 1.2f);
    for (Man &man : men_) {
        if (man.unit != event.a || man.dead) {
            continue;
        }
        const int rank = man.slot / std::max(1, grid.files);
        const float nerve = roll(man, 61);
        if (rank > 1 && nerve < 0.6f) {
            continue;
        }
        if (pike && man.mounted && nerve < 0.72f) {
            play(man, Clip::Rear, true);
            man.vel = man.vel * 0.15f;
            cue(SoldierCue::Type::Neigh, man, headingOf(man.facing), chestOf(true), 1.f, 0.f);
            continue;
        }
        man.burst =
            (0.25f + 0.75f * nerve) * strength * tuning_.burstDepth * defender.depth * (pike ? 0.25f : 1.f) + 5.f;
        man.busy = false;
    }
}

void SoldierLayer::shatter(const Battle &battle, UnitId source, std::size_t knownUnits) {
    const Unit &unit = battle.unit(source);
    const UnitId origin = unit.origin != kNoUnit ? unit.origin : unit.id;
    std::vector<UnitId> parts{source};
    for (std::size_t id = knownUnits; id < battle.units().size(); ++id) {
        const Unit &part = battle.unit(static_cast<UnitId>(id));
        if (part.origin == origin && part.id != source) {
            parts.push_back(part.id);
        }
    }
    if (parts.size() < 2) {
        return;
    }
    // The remnants fan out across the scatter direction; each man runs with the one on his side.
    const float base = unit.facing;
    const auto offsetOf = [&](UnitId id) {
        const Unit &part = battle.unit(id);
        return part.scatterAngle ? angDiff(*part.scatterAngle, base) : 0.f;
    };
    std::stable_sort(parts.begin(), parts.end(), [&](UnitId a, UnitId b) { return offsetOf(a) < offsetOf(b); });
    const Vec2 lateral{-std::sin(base), std::cos(base)};
    std::vector<std::size_t> pool;
    for (std::size_t i = 0; i < men_.size(); ++i) {
        if (men_[i].unit == source && !men_[i].dead) {
            pool.push_back(i);
        }
    }
    std::stable_sort(pool.begin(), pool.end(), [&](std::size_t a, std::size_t b) {
        return dot(men_[a].pos, lateral) < dot(men_[b].pos, lateral);
    });
    const UnitType &type = battle.typeOf(unit);
    std::size_t next = 0;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        bands_[parts[index]].started = true;
        const bool last = index + 1 == parts.size();
        const std::size_t want =
            last ? pool.size() - next : static_cast<std::size_t>(soldierCount(type, battle.unit(parts[index]).men));
        for (std::size_t k = 0; k < want && next < pool.size(); ++k) {
            Man &man = men_[pool[next++]];
            man.unit = parts[index];
            man.slot = -1;
        }
    }
}

// ---- Numbers --------------------------------------------------------------------------------------------------

// Brings the men on screen in line with the rules: newcomers appear, and the dead become a debt that blows and balls
// pay off over the next moments.
void SoldierLayer::settle(const Battle &battle, const Unit &unit) {
    Band &band = bands_[unit.id];
    const UnitType &type = battle.typeOf(unit);
    int have = 0;
    for (const Man &man : men_) {
        have += man.unit == unit.id && !man.dead ? 1 : 0;
    }
    if (unit.state == UnitState::Gone) {
        if (have == 0) {
            return;
        }
        for (Man &man : men_) {
            if (man.unit != unit.id || man.dead) {
                continue;
            }
            if (unit.gone == GoneReason::GeneralKilled && man.kind == SoldierKind::General) {
                kill(man, capped(man.pos - (unit.pos + band.threat), 2.f), 0.f);
                continue;
            }
            // The unit is no more; its men run on by themselves until they are out of the story.
            const bool offField = unit.gone == GoneReason::Fled || unit.gone == GoneReason::Withdrawn;
            const Vec2 away = offField ? headingOf(man.facing)
                                       : normalized(man.pos - (unit.pos + band.threat), headingOf(man.facing));
            const float pace = (man.mounted ? 7.f : 2.4f) * (0.75f + 0.5f * roll(man, 71));
            const float turn = (roll(man, 72) - 0.5f) * (offField ? 0.3f : 1.4f);
            const Vec2 vel = rotated({}, turn, away) * pace;
            const Clip clip = figureHasClip(man.figure, Clip::Flee) ? Clip::Flee : Clip::Run;
            bolt(man, man.figure, clip, vel, offField ? 8.f : 24.f);
            man.dead = true;
        }
        return;
    }
    const int needed = soldierCount(type, unit.men);
    if (!band.started) {
        band.started = true;
        const SoldierGrid grid = soldierGrid(type, unit);
        for (int i = 0; i < needed; ++i) {
            Man &man = enlist(unit, type, rotated(unit.pos, unit.facing, soldierSlot(grid, i)), unit.facing);
            man.slot = i;
            if (type.general && i == grid.files / 2) {
                man.figure = generalFigureOf(type);
                man.kind = SoldierKind::General;
                man.mounted = true;
            }
        }
        return;
    }
    for (; have < needed; ++have) {
        // New men (a merge that brought fewer soldiers than troops, or a spawn) run in from the unit centre.
        enlist(unit, type, unit.pos, unit.facing);
    }
    band.debt = std::max(0, have - needed);
    // Routing men who slip away are not casualties.
    if (band.debt > 0 && unit.state == UnitState::Routing && unit.contacts.empty() && band.balls.empty()) {
        for (Man &man : men_) {
            if (band.debt == 0) {
                break;
            }
            if (man.unit != unit.id || man.dead || man.kind == SoldierKind::General || roll(man, 73) > 0.4f) {
                continue;
            }
            const float turn = roll(man, 74) < 0.5f ? 0.9f : -0.9f;
            bolt(man, man.figure, figureHasClip(man.figure, Clip::Flee) ? Clip::Flee : Clip::Run,
                 rotated({}, turn, normalized(man.vel, headingOf(man.facing))) * std::max(1.6f, length(man.vel)), 24.f);
            man.dead = true;
            band.debt -= 1;
        }
    }
    band.debtAge = band.debt > 0 ? band.debtAge + kTickShow : 0.f;
}

// Drops the dead, rebuilds the index, and closes the ranks. When a man falls, only those behind him in his own file
// step up; a file that has grown two shorter than the longest gets one man from its rear.
void SoldierLayer::renumber(const Battle &battle) {
    std::erase_if(men_, [](const Man &man) { return man.dead; });
    std::stable_sort(men_.begin(), men_.end(),
                     [](const Man &a, const Man &b) { return a.unit != b.unit ? a.unit < b.unit : a.slot < b.slot; });
    std::vector<std::vector<Man *>> files;
    for (std::size_t first = 0; first < men_.size();) {
        const UnitId id = men_[first].unit;
        std::size_t last = first;
        while (last < men_.size() && men_[last].unit == id) {
            last += 1;
        }
        const Unit &unit = battle.unit(id);
        const int count = std::max(1, soldierGrid(battle.typeOf(unit), unit).files);
        Band &band = bands_[id];
        const bool regrid = band.files != count;
        if (regrid && band.files > 0 && !routedState(unit.state)) {
            // A new formation: the nearest men take the front ranks, each on his own side.
            const auto along = [&](const Man &man) { return toLocal(man.pos, unit.pos, unit.facing); };
            const auto begin = men_.begin() + static_cast<std::ptrdiff_t>(first);
            const auto end = men_.begin() + static_cast<std::ptrdiff_t>(last);
            std::stable_sort(begin, end, [&](const Man &a, const Man &b) { return along(a).x > along(b).x; });
            for (auto rank = begin; rank < end; rank += std::min<std::ptrdiff_t>(count, end - rank)) {
                std::stable_sort(rank, rank + std::min<std::ptrdiff_t>(count, end - rank),
                                 [&](const Man &a, const Man &b) { return along(a).y < along(b).y; });
            }
        }
        band.files = count;
        files.assign(static_cast<std::size_t>(count), {});
        const auto shortest = [&] {
            return std::min_element(files.begin(), files.end(),
                                    [](const auto &a, const auto &b) { return a.size() < b.size(); });
        };
        for (std::size_t i = first; i < last; ++i) {
            if (!regrid && men_[i].slot >= 0) {
                files[static_cast<std::size_t>(men_[i].slot % count)].push_back(&men_[i]);
            }
        }
        for (std::size_t i = first; i < last; ++i) {
            if (regrid || men_[i].slot < 0) {
                shortest()->push_back(&men_[i]);
            }
        }
        for (;;) {
            const auto low = shortest();
            const auto gap = std::distance(files.begin(), low);
            auto donor = files.end();
            for (auto it = files.begin(); it != files.end(); ++it) {
                if (it->size() < low->size() + 2) {
                    continue;
                }
                const auto far = std::abs(std::distance(files.begin(), it) - gap);
                if (donor == files.end() || far < std::abs(std::distance(files.begin(), donor) - gap)) {
                    donor = it;
                }
            }
            if (donor == files.end()) {
                break;
            }
            low->push_back(donor->back());
            donor->pop_back();
        }
        for (std::size_t file = 0; file < files.size(); ++file) {
            for (std::size_t rank = 0; rank < files[file].size(); ++rank) {
                files[file][rank]->slot = static_cast<int>(rank * files.size() + file);
            }
        }
        first = last;
    }
    std::fill(indexOf_.begin(), indexOf_.end(), -1);
    for (std::size_t i = 0; i < men_.size(); ++i) {
        indexOf_[men_[i].id] = static_cast<int>(i);
    }
    attackers_.assign(men_.size(), 0);
    for (Man &man : men_) {
        const Man *foe = man.foe != 0 ? find(man.foe) : nullptr;
        if (foe == nullptr || foe->side == man.side || battle.unit(foe->unit).state == UnitState::Gone) {
            man.foe = 0;
            continue;
        }
        attackers_[static_cast<std::size_t>(indexOf_[foe->id])] += 1;
    }
}

// ---- What a unit's men see ------------------------------------------------------------------------------------

void SoldierLayer::look(const Battle &battle, float fraction) {
    sights_.resize(battle.units().size());
    for (const Unit &unit : battle.units()) {
        Sight &sight = sights_[unit.id];
        sight = {};
        sight.unit = &unit;
        sight.type = &battle.typeOf(unit);
        if (unit.state == UnitState::Gone) {
            continue;
        }
        const Pose pose = interpolatedPose(unit, fraction);
        sight.pos = pose.pos;
        sight.facing = pose.facing;
        sight.vel = capped((unit.pos - unit.prevPos) * (1.f / kTickSeconds), 14.f);
        sight.grid = soldierGrid(*sight.type, unit);
        sight.formation = unit.formation;
        sight.bend = unit.formation == Formation::Column ? bands_[unit.id].bend : 0.f;
        sight.loose = unitLooseness(battle, unit, tuning_);
        sight.routed = routedState(unit.state);
        sight.engaged = !unit.contacts.empty() && !sight.routed;
        const bool still = unit.speed < 0.1f;
        if (sight.type->range > 0.f) {
            sight.loading = still && unit.reloadSec > 0.f;
        }
        for (const Unit &other : battle.units()) {
            if (other.side == unit.side || other.state == UnitState::Gone || routedState(other.state)) {
                continue;
            }
            const float distance = length(other.pos - unit.pos);
            const Vec2 local = toLocal(other.pos, pose.pos, pose.facing);
            const bool ahead = local.x > std::abs(local.y) * 0.4f;
            if (sight.type->pike && (ahead || unit.formation == Formation::Ring) && distance < kBraceMeters &&
                battle.typeOf(other).cls == UnitClass::Cavalry) {
                sight.brace = true;
            }
            if (sight.type->range > 0.f && ahead && still && distance < sight.type->range * 1.15f) {
                sight.takeAim = true;
            }
        }
    }
}

// A man's place in the ranks, or in the crowd that is running away.
Vec2 SoldierLayer::station(const Man &man, const Sight &sight, const Band &band, float seconds) const {
    const Unit &unit = *sight.unit;
    const std::uint32_t seed = man.id;
    // Broken and routing units keep the grid turned toward the enemy, so the ranks do not swap ends as they turn.
    const float frame = sight.routed ? sight.facing + kPi : sight.facing;
    Vec2 local = formationSlot(sight.grid, man.slot, sight.formation) * (1.f + sight.loose * tuning_.looseSpread);
    const float untidy = tuning_.untidy * (0.6f + sight.loose);
    local.x += (soldierNoise(seed, 0, 1) - 0.5f) * sight.grid.rankSpacing * untidy * 2.f;
    local.y += (soldierNoise(seed, 0, 2) - 0.5f) * sight.grid.fileSpacing * untidy * 2.f;
    if (sight.loose > 0.35f) {
        // Shaken men shift about, mostly backward.
        local.x -= drift(seed, 5, seconds, 9.f) * 5.f * sight.loose;
        local.y += (drift(seed, 6, seconds, 11.f) - 0.5f) * 5.f * sight.loose;
    }
    if (unit.charging && !sight.engaged) {
        // Each horse has its own speed; the gap grows with the run.
        const float run = std::clamp(unit.runDist / 110.f, 0.f, 1.f);
        local.x += (soldierNoise(seed, 0, 4) - 0.45f) * 2.f * tuning_.chargeEager * run;
        local.y += (drift(seed, 7, seconds, 6.f) - 0.5f) * 3.f * run;
    }
    if (unit.state == UnitState::Routing) {
        const float spread = std::clamp(unit.routSec / 24.f, 0.f, 1.f);
        const float angle = soldierNoise(seed, 0, 8) * 2.f * kPi;
        const float lag = soldierNoise(seed, 0, 9);
        local = local * (1.f + 0.5f * spread) +
                Vec2{std::cos(angle), std::sin(angle)} * (tuning_.routSpread * unit.frontage * 0.5f * spread * lag);
        local.x += tuning_.routStream * unit.depth * lag * lag * (0.4f + spread);
        local.y += (drift(seed, 10, seconds, 7.f) - 0.5f) * 14.f * spread;
    }
    if (band.rallyAge >= 0.f && !sight.routed) {
        // Gather on the banner, then re-form the ranks.
        const float angle = soldierNoise(seed, 0, 11) * 2.f * kPi;
        const float radius = std::sqrt(soldierNoise(seed, 0, 12)) * tuning_.gatherRadius;
        const Vec2 gather{-unit.depth * 0.3f + std::cos(angle) * radius, std::sin(angle) * radius};
        const float t = smooth((band.rallyAge - tuning_.gatherSec) / std::max(tuning_.reformSec, 0.1f));
        local = gather + (local - gather) * t;
    }
    if (std::abs(sight.bend) > 1e-4f) {
        // A column follows its leaders round the bend instead of swinging its ends like a plank.
        const float turn = sight.bend * local.x;
        const float across = 1.f / sight.bend - local.y;
        local = {std::sin(turn) * across, 1.f / sight.bend - std::cos(turn) * across};
    }
    return rotated(sight.pos, frame, local);
}

// ---- One man --------------------------------------------------------------------------------------------------

// The nearest enemy worth going for: not already set upon by enough comrades, and preferably one who is hurting a
// comrade in trouble.
void SoldierLayer::seekFoe(Man &man, const Sight &sight) {
    const Vec2 ahead = headingOf(sight.facing);
    const float radius = sight.engaged ? tuning_.seekRadius : 7.f;
    float best = 1e9f;
    std::uint32_t found = 0;
    grid_.near(man.pos, radius, [&](std::size_t j) {
        const Man &other = men_[j];
        if (other.side == man.side || other.dead) {
            return;
        }
        const Vec2 d = other.pos - man.pos;
        const float distance = length(d);
        if (distance > radius) {
            return;
        }
        int busy = attackers_[j] - (man.foe == other.id ? 1 : 0);
        float score = distance;
        score += std::max(0.f, static_cast<float>(busy) + 1.f - tuning_.gangUp) * 9.f;
        // Two against one is good fighting.
        score -= busy == 1 ? 1.5f : 0.f;
        score += dot(d, ahead) < 0.f ? 4.f : 0.f;
        if (const Man *victim = other.foe != 0 ? find(other.foe) : nullptr; victim != nullptr && victim->id != man.id) {
            const int trouble = attackers_[static_cast<std::size_t>(indexOf_[victim->id])];
            score -= trouble > 1 ? 3.f : 0.f;
        } else if (other.foe == man.id) {
            score -= 4.f;
        }
        score += soldierNoise(man.id, static_cast<int>(other.id), 81) * 2.f;
        if (score < best) {
            best = score;
            found = other.id;
        }
    });
    if (found != man.foe) {
        if (const Man *old = man.foe != 0 ? find(man.foe) : nullptr) {
            attackers_[static_cast<std::size_t>(indexOf_[old->id])] -= 1;
        }
        if (found != 0) {
            attackers_[static_cast<std::size_t>(indexOf_[found])] += 1;
        }
        man.foe = found;
    }
}

void SoldierLayer::stagger(Man &man, Vec2 push) {
    if (man.burst > 0.f) {
        return;
    }
    man.vel = man.vel * 0.3f + push;
    play(man, Clip::Hit, true);
}

void SoldierLayer::kill(Man &man, Vec2 push, float delay) {
    if (man.dead) {
        return;
    }
    man.dead = true;
    FallenSoldier body;
    body.pos = man.pos;
    body.side = man.side;
    body.kind = man.kind;
    body.figure = man.figure;
    body.shade = 0.92f + 0.16f * soldierNoise(man.id, 0, 21);
    body.facing = man.facing;
    body.vel = capped(man.vel * 0.7f + push, 9.f);
    const bool fromFront = dot(push, headingOf(man.facing)) < 0.f;
    body.clip = fromFront ? Clip::FallBack : Clip::FallFront;
    if (man.mounted) {
        const bool ming = man.figure == Figure::MingGuard || man.figure == Figure::MingRider;
        if (ming && roll(man, 91) < tuning_.unhorseShare) {
            // Thrown; the horse bolts without him.
            body.figure = Figure::MingThrown;
            const float turn = (roll(man, 92) - 0.5f) * 2.2f;
            const float pace = std::max(5.f, length(man.vel)) * (0.9f + 0.4f * roll(man, 93));
            bolt(man, Figure::Horse, Clip::Run, rotated({}, man.facing + turn, {pace, 0.f}), 36.f);
            cue(SoldierCue::Type::Neigh, man, headingOf(man.facing), chestOf(true), 0.7f, delay);
        } else {
            body.clip = Clip::FallBack;
        }
    }
    bodies_.push_back(body);
    const auto cap = static_cast<std::size_t>(std::max(0.f, tuning_.bodyCap));
    if (bodies_.size() > cap) {
        bodies_.erase(bodies_.begin(), bodies_.begin() + static_cast<std::ptrdiff_t>(bodies_.size() - cap));
    }
    cue(SoldierCue::Type::Death, man, normalized(push, headingOf(man.facing)), chestOf(man.mounted),
        man.mounted ? 1.5f : 1.f, delay);
}

// A blow lands: it kills when the rules owe a death, otherwise it is parried or makes the man stagger.
void SoldierLayer::strike(Man &man, Man &foe, float delay) {
    const Vec2 dir = normalized(foe.pos - man.pos, headingOf(man.facing));
    Band &band = bands_[foe.unit];
    const float weight = man.mounted ? 1.5f : 1.f;
    if (band.debt > 0 && foe.kind != SoldierKind::General) {
        band.debt -= 1;
        cue(SoldierCue::Type::Wound, foe, dir, chestOf(foe.mounted), weight, delay);
        kill(foe, dir * (2.2f * weight), delay);
        return;
    }
    if (roll(foe, 101) < tuning_.parryShare) {
        cue(SoldierCue::Type::Clash, foe, dir * -1.f, chestOf(foe.mounted), weight, delay);
        foe.vel = foe.vel + dir * 0.4f;
        // He strikes back at whoever struck him.
        if (!foe.busy) {
            foe.pause = std::min(foe.pause, 0.12f);
        }
        return;
    }
    cue(SoldierCue::Type::Wound, foe, dir, chestOf(foe.mounted), 0.6f * weight, delay);
    stagger(foe, dir * (foe.mounted ? 0.7f : 1.5f) * weight);
}

void SoldierLayer::act(Man &man, const Sight &sight, float seconds, float dt, float delay) {
    const Unit &unit = *sight.unit;
    const Band &band = bands_[man.unit];
    const float show = dt / kShowRate;
    const bool cavalry = man.mounted;
    const float topSpeed = cavalry ? tuning_.maxSpeedCavalry : tuning_.maxSpeedInfantry;
    const Vec2 post = station(man, sight, band, seconds);
    const Vec2 toPost = post - man.pos;
    const float postDistance = length(toPost);
    man.pause = std::max(0.f, man.pause - show);
    man.wheel = std::max(0.f, man.wheel - show);
    man.seekIn -= show;

    // Nerve goes at a different moment for every man: the rear first, the stubborn last.
    if (sight.routed && !man.panicked) {
        const int rank = man.slot / std::max(1, sight.grid.files);
        const float rear =
            sight.grid.ranks > 1 ? static_cast<float>(rank) / static_cast<float>(sight.grid.ranks - 1) : 1.f;
        const float nerve = (1.f - rear) * 0.45f + soldierNoise(man.id, 0, 14) * 0.4f;
        const float progress = unit.state == UnitState::Routing ? 1.f : 1.f - unit.brokenSec / kBrokenSec;
        if (progress >= nerve) {
            man.panicked = true;
            man.foe = 0;
            man.busy = false;
            if (!cavalry && man.kind != SoldierKind::General) {
                cue(SoldierCue::Type::Drop, man, headingOf(man.facing), 0.f, 1.f, delay);
            }
        }
    } else if (!sight.routed) {
        man.panicked = false;
    }
    const bool running = man.panicked;

    // Whom to fight.
    if (running) {
        man.foe = 0;
    } else if (man.seekIn <= 0.f) {
        man.seekIn = 0.18f + 0.22f * roll(man, 111);
        if (sight.engaged || sight.routed) {
            seekFoe(man, sight);
        } else {
            man.foe = 0;
        }
    }
    Man *foe = man.foe != 0 ? find(man.foe) : nullptr;
    if (foe != nullptr && length(foe->pos - post) > tuning_.leash + unit.depth * 0.5f) {
        foe = nullptr;
    }

    // Fire.
    if (man.shotIn >= 0.f && !running) {
        man.shotIn -= show;
        if (man.shotIn < 0.f && !(man.busy && man.clip == Clip::Rear)) {
            const int rank = man.slot / std::max(1, sight.grid.files);
            play(man, cavalry || rank > 0 ? Clip::Shoot : Clip::ShootKneel, true);
            // The pieces are already levelled; only the end of the aim is seen.
            man.clock = man.prevClock = clipInfo(Clip::Shoot).strike * clipInfo(Clip::Shoot).seconds * 0.65f;
        }
    }

    Vec2 want{};
    float face = sight.routed ? sight.facing + kPi : sight.facing;
    const bool ringed = sight.formation == Formation::Ring && !sight.routed;
    if (ringed) {
        face = std::atan2(post.y - sight.pos.y, post.x - sight.pos.x);
    }
    bool faceTravel = cavalry;

    if (man.burst > 0.f) {
        // Riding through them.
        const Vec2 dir = headingOf(man.facing);
        const float speed = std::max(2.2f, std::max(length(man.vel), length(sight.vel)) * 0.97f);
        want = dir * std::max(speed * tuning_.burstSpeed, 2.6f);
        man.vel = want;
        bool hit = false;
        grid_.near(man.pos + dir * 1.8f, tuning_.trampleRadius, [&](std::size_t j) {
            Man &other = men_[j];
            if (other.side == man.side || other.dead || (other.busy && other.clip == Clip::Hit) ||
                length(other.pos - (man.pos + dir * 1.8f)) > tuning_.trampleRadius) {
                return;
            }
            hit = true;
            Vec2 aside = normalized(other.pos - man.pos, dir);
            aside = normalized(aside * 0.6f + dir * 0.6f, dir);
            Band &victim = bands_[other.unit];
            cue(SoldierCue::Type::Trample, other, aside, chestOf(false) * 0.6f, 1.2f, delay);
            if (victim.debt > 0 && other.kind != SoldierKind::General) {
                victim.debt -= 1;
                kill(other, aside * tuning_.trampleShove, delay);
            } else if (other.burst <= 0.f) {
                stagger(other, aside * (other.mounted ? 1.2f : tuning_.trampleShove * 0.7f));
            }
        });
        if (hit && !man.busy) {
            play(man, cavalry ? Clip::Sweep : Clip::AttackA, true);
        }
        man.burst -= length(want) * dt;
        if (hit) {
            man.burst -= 0.8f;
        }
        face = man.facing;
    } else if (running) {
        // Away, each on his own line, shying from any enemy close by.
        want = sight.vel + toPost * 0.35f;
        const float pace =
            std::max(length(sight.vel) * 1.25f, cavalry ? 5.f : 1.9f) * (0.8f + 0.45f * soldierNoise(man.id, 0, 15));
        Vec2 shy{};
        grid_.near(man.pos, 9.f, [&](std::size_t j) {
            const Man &other = men_[j];
            const Vec2 d = man.pos - other.pos;
            const float distance = length(d);
            if (other.side != man.side && distance < 9.f && distance > 1e-3f) {
                shy = shy + d * ((9.f - distance) / (9.f * distance));
            }
        });
        want = capped(want + shy * 2.5f, pace);
        if (length(want) < 0.6f && unit.state == UnitState::Broken) {
            want = headingOf(sight.facing) * pace;
        }
        faceTravel = true;
        face = sight.facing;
    } else if (foe != nullptr) {
        const Vec2 d = foe->pos - man.pos;
        const float distance = length(d);
        const Vec2 dir = normalized(d, headingOf(man.facing));
        const float reach = reachOf(man.figure);
        const Vec2 side{-dir.y, dir.x};
        const float hand = soldierNoise(man.id, man.blows, 17) < 0.5f ? 1.f : -1.f;
        const float hurry = cavalry ? 3.6f : 1.5f;
        face = std::atan2(dir.y, dir.x);
        faceTravel = false;
        if (cavalry && man.wheel > 0.f) {
            // Rides past and comes round for another pass.
            want = capped(side * hand + dir * (man.wheel > 0.45f ? -0.5f : 0.7f), 1.f) * hurry;
            faceTravel = true;
        } else if (distance > reach) {
            want = dir * hurry * (0.8f + 0.4f * soldierNoise(man.id, 0, 18)) + foe->vel * 0.5f;
            faceTravel = cavalry && distance > reach * 1.5f;
        } else {
            // In reach: circle, give ground, and wait for the opening.
            want = side * (hand * (cavalry ? 0.5f : 0.28f));
            if (distance < reach * 0.62f) {
                want = want - dir * 0.6f;
            }
            if (!man.busy && man.pause <= 0.f) {
                const bool alternate = roll(man, 121) < 0.45f;
                if (cavalry && roll(man, 122) < 0.1f) {
                    play(man, Clip::Rear, true);
                    cue(SoldierCue::Type::Neigh, man, dir, chestOf(true), 0.6f, delay);
                } else {
                    play(man, alternate ? Clip::AttackB : Clip::AttackA, true);
                }
                man.pause = clipInfo(man.clip).seconds + tuning_.pauseMin +
                            (tuning_.pauseMax - tuning_.pauseMin) * roll(man, 123);
                man.blows += 1;
                if (cavalry && roll(man, 124) < tuning_.wheelShare) {
                    man.wheel = clipInfo(man.clip).seconds + 0.9f;
                }
            }
        }
        // Do not chase farther than the leash.
        if (postDistance > tuning_.leash) {
            want = want + toPost * (0.12f * (postDistance - tuning_.leash));
        }
    } else {
        // Keep station. Small differences are not worth a step.
        want = sight.vel;
        if (sight.bend != 0.f) {
            const float turn = sight.bend * dot(post - sight.pos, headingOf(sight.facing));
            want = rotated({}, turn, sight.vel);
        }
        if (postDistance > tuning_.stationSlack || length(sight.vel) > kMovingSpeed) {
            // Everyone notices a gap in his own time, so ranks close up man by man.
            want = want + toPost * (tuning_.stationPull * (0.45f + 0.9f * soldierNoise(man.id, 0, 23)));
        }
        const float own = (cavalry ? 1.f : 0.8f) + length(sight.vel) * 1.35f;
        want = capped(want, sight.engaged || band.rallyAge >= 0.f ? std::max(own, cavalry ? 4.f : 1.7f) : own + 0.8f);
        faceTravel = length(want) > (cavalry ? 0.8f : 0.6f) &&
                     (length(sight.vel) > kMovingSpeed || postDistance > (cavalry ? 7.f : 6.f) ||
                      (postDistance > 3.f && dot(want, headingOf(face)) < 0.f));
    }

    // Busy clips: the blow, the shot, and the end.
    if (man.busy) {
        const ClipInfo &info = clipInfo(man.clip);
        const float before = man.clock;
        man.clock += show;
        const float mark = info.strike * info.seconds;
        if (!man.struck && before < mark && man.clock >= mark) {
            man.struck = true;
            if (man.clip == Clip::Shoot || man.clip == Clip::ShootKneel) {
                const Vec2 aim = sight.formation == Formation::Column && band.hasThreat
                                     ? normalized(band.threat, headingOf(man.facing))
                                     : headingOf(man.facing);
                const float up = cavalry                        ? kRiderMuzzleUp
                                 : man.clip == Clip::ShootKneel ? kKneelMuzzleUp
                                                                : kFootMuzzleUp;
                cue(SoldierCue::Type::Shot, man, aim, up, cavalry ? 0.8f : 1.f, delay);
            } else if (man.clip == Clip::AttackA || man.clip == Clip::AttackB) {
                if (foe != nullptr && length(foe->pos - man.pos) < reachOf(man.figure) * 1.45f) {
                    strike(man, *foe, delay);
                }
            }
        }
        const bool riding = man.clip == Clip::Sweep || (man.clip == Clip::Shoot && cavalry);
        if (man.clip == Clip::Hit) {
            want = man.vel * 0.9f;
            face = man.facing;
        } else if (!riding && man.burst <= 0.f) {
            // Planted, with a lunge into the blow.
            const bool lunge = (man.clip == Clip::AttackA || man.clip == Clip::AttackB) && man.clock < mark;
            want = lunge ? headingOf(man.facing) * (cavalry ? 0.6f : 0.9f) : Vec2{};
            faceTravel = false;
        }
        if (man.clock >= info.seconds) {
            man.busy = false;
            man.clock = info.seconds;
        }
    }

    // Move.
    const bool column = sight.formation == Formation::Column && man.burst <= 0.f && foe == nullptr;
    const float accel = (column    ? tuning_.accelColumn
                         : cavalry ? tuning_.accelCavalry
                                   : tuning_.accelInfantry) *
                        (0.8f + 0.4f * soldierNoise(man.id, 0, 19)) * (length(want) < length(man.vel) ? 1.8f : 1.f);
    man.vel = capped(man.vel + capped(want - man.vel, accel * dt), topSpeed);
    man.pos = man.pos + man.vel * dt;
    const float speed = length(man.vel);
    if (faceTravel && speed > 0.35f) {
        face = std::atan2(man.vel.y, man.vel.x);
    }
    const float turn = (cavalry ? kTurnHorse : kTurnFoot) * dt;
    man.facing += std::clamp(angDiff(face, man.facing), -turn, turn);

    if (man.busy) {
        return;
    }
    // What he looks like doing it.
    if (speed > kMovingSpeed) {
        const bool fast = speed > (cavalry ? kRunHorse : kRunFoot);
        const Clip clip = running && !cavalry ? Clip::Flee : fast ? Clip::Run : Clip::Walk;
        play(man, figureHasClip(man.figure, clip) ? clip : Clip::Run, false);
        const float stride = cavalry ? (fast ? kStrideRunHorse : kStrideWalkHorse)
                                     : (fast || running ? kStrideRunFoot : kStrideWalkFoot);
        man.clock += speed * dt / stride;
        return;
    }
    const int rank = man.slot / std::max(1, sight.grid.files);
    Clip rest = Clip::Idle;
    if (sight.loading && !sight.engaged) {
        rest = Clip::Load;
    } else if (sight.engaged && !cavalry) {
        rest = Clip::Guard;
    } else if ((sight.brace && (rank < kBracedRanks || ringed)) || (sight.takeAim && rank < kFiringRanks)) {
        rest = Clip::Guard;
    }
    play(man, rest, false);
    const ClipInfo &info = clipInfo(man.clip);
    man.clock = info.loop ? man.clock + show / info.seconds * (0.8f + 0.4f * soldierNoise(man.id, 0, 20))
                          : std::min(man.clock + show, info.seconds);
}

// ---- Deaths the rules have decided ----------------------------------------------------------------------------

void SoldierLayer::landBalls(const Unit &unit, float show, float delay) {
    Band &band = bands_[unit.id];
    if (band.balls.empty()) {
        return;
    }
    std::size_t landed = 0;
    for (float &ball : band.balls) {
        ball -= show;
        landed += ball <= 0.f ? 1 : 0;
    }
    std::vector<std::size_t> men;
    for (std::size_t i = 0; landed > 0 && i < men_.size(); ++i) {
        if (men_[i].unit == unit.id && !men_[i].dead) {
            men.push_back(i);
        }
    }
    const Vec2 dir = normalized(unit.pos - band.shotFrom, {1.f, 0.f});
    // Nearer the guns, likelier hit.
    std::stable_sort(men.begin(), men.end(),
                     [&](std::size_t a, std::size_t b) { return dot(men_[a].pos, dir) < dot(men_[b].pos, dir); });
    for (std::size_t n = 0; n < landed && !men.empty(); ++n) {
        const std::size_t left = band.balls.size() - n;
        const float r = soldierNoise(unit.id, moment_ * 97 + static_cast<int>(n), 131);
        const auto pick = std::min(men.size() - 1, static_cast<std::size_t>(r * r * static_cast<float>(men.size())));
        Man &man = men_[men[pick]];
        const float chance = static_cast<float>(band.debt) / static_cast<float>(std::max<std::size_t>(left, 1));
        if (man.dead) {
            continue;
        }
        if (band.debt > 0 && man.kind != SoldierKind::General && roll(man, 132 + static_cast<int>(n)) < chance) {
            band.debt -= 1;
            cue(SoldierCue::Type::Wound, man, dir, chestOf(man.mounted), 1.f, delay);
            kill(man, dir * 2.f, delay);
        } else {
            Man near = man;
            near.pos = man.pos + Vec2{roll(man, 133) - 0.5f, roll(man, 134) - 0.5f} * 7.f;
            cue(SoldierCue::Type::Ball, near, dir, 0.f, 1.f, delay);
            if (!man.busy && roll(man, 135) < 0.3f) {
                stagger(man, dir * 0.4f);
            }
        }
    }
    band.balls.erase(band.balls.begin(), band.balls.begin() + static_cast<std::ptrdiff_t>(landed));
}

// Deaths that no blow has explained in time: the man most exposed to the threat goes down.
void SoldierLayer::forceFalls(const Battle &battle, const Unit &unit, float delay) {
    Band &band = bands_[unit.id];
    if (band.debt <= 0 || !band.balls.empty() || band.debtAge < tuning_.killPatience) {
        return;
    }
    Vec2 threat = band.hasThreat ? band.threat : headingOf(unit.facing);
    if (!unit.contacts.empty() && unit.contacts.front() < battle.units().size()) {
        threat = battle.unit(unit.contacts.front()).pos - unit.pos;
    }
    threat = normalized(threat, headingOf(unit.facing));
    for (int n = (band.debt + 3) / 4; n > 0; --n) {
        Man *victim = nullptr;
        float best = -1e9f;
        for (Man &man : men_) {
            if (man.unit != unit.id || man.dead || (man.kind == SoldierKind::General && best > -1e8f)) {
                continue;
            }
            const auto index = static_cast<std::size_t>(indexOf_[man.id]);
            const float score = man.kind == SoldierKind::General
                                    ? -1e8f
                                    : dot(man.pos - unit.pos, threat) + 4.f * static_cast<float>(attackers_[index]) +
                                          6.f * roll(man, 141);
            if (score > best) {
                best = score;
                victim = &man;
            }
        }
        if (victim == nullptr) {
            return;
        }
        band.debt -= 1;
        cue(SoldierCue::Type::Wound, *victim, threat * -1.f, chestOf(victim->mounted), 1.f, delay);
        kill(*victim, threat * -1.8f, delay);
    }
}

// ---- Room to stand --------------------------------------------------------------------------------------------

void SoldierLayer::separate() {
    grid_.build(men_);
    const float widest = std::max(tuning_.spacingCavalry, tuning_.spacingInfantry);
    for (std::size_t i = 0; i < men_.size(); ++i) {
        Man &man = men_[i];
        if (man.dead) {
            continue;
        }
        grid_.near(man.pos, widest, [&](std::size_t j) {
            Man &other = men_[j];
            if (j <= i || other.dead) {
                return;
            }
            const float mine = man.mounted ? tuning_.spacingCavalry : tuning_.spacingInfantry;
            const float theirs = other.mounted ? tuning_.spacingCavalry : tuning_.spacingInfantry;
            const float want = (mine + theirs) * 0.5f;
            Vec2 d = man.pos - other.pos;
            float l = length(d);
            if (l >= want) {
                return;
            }
            if (l < 1e-4f) {
                const float a = soldierNoise(man.id, static_cast<int>(other.id), 151) * 2.f * kPi;
                d = {std::cos(a), std::sin(a)};
                l = 0.f;
            } else {
                d = d * (1.f / l);
            }
            const float push = (want - l) * 0.3f;
            // A horse at speed shoulders others aside and is hardly moved itself.
            const float share = man.burst > 0.f                ? 0.1f
                                : other.burst > 0.f            ? 0.9f
                                : man.mounted == other.mounted ? 0.5f
                                : man.mounted                  ? 0.3f
                                                               : 0.7f;
            man.pos = man.pos + d * (push * share);
            other.pos = other.pos - d * (push * (1.f - share));
        });
    }
}

// Outside a melee, a shattering, or a rout, men never stray more than the margin from the rules box. Right after such
// a state they are eased back in; once the unit is settled the bound is hard.
void SoldierLayer::holdBounds(float dt) {
    constexpr float kEaseMetersPerSecond = 6.f;
    for (Man &man : men_) {
        const Sight &sight = sights_[man.unit];
        const Unit &unit = *sight.unit;
        if (man.dead || !unit.contacts.empty() || sight.routed || unit.state == UnitState::Gone || man.burst > 0.f) {
            continue;
        }
        const float margin = unit.depth * tuning_.clampOutside;
        const float step = bands_[man.unit].calmSec >= kSettleSec ? 1e9f : kEaseMetersPerSecond * dt;
        const Vec2 local = toLocal(man.pos, sight.pos, sight.facing);
        const Vec2 bound{std::clamp(local.x, -unit.depth * 0.5f - margin, unit.depth * 0.5f + margin),
                         std::clamp(local.y, -unit.frontage * 0.5f - margin, unit.frontage * 0.5f + margin)};
        man.pos = rotated(sight.pos, sight.facing, local + capped(bound - local, step));
    }
}

// ---- The tick -------------------------------------------------------------------------------------------------

void SoldierLayer::substep(const Battle &battle, float fraction, float dt, float delay) {
    moment_ += 1;
    look(battle, fraction);
    grid_.build(men_);
    const float seconds = battle.battleSeconds() + (fraction - 1.f) * kTickSeconds;
    for (const Unit &unit : battle.units()) {
        if (unit.state != UnitState::Gone) {
            landBalls(unit, dt / kShowRate, delay);
        }
    }
    const float mostStep = tuning_.maxSpeedCavalry * dt * 1.4f;
    std::vector<Vec2> before(men_.size());
    for (std::size_t i = 0; i < men_.size(); ++i) {
        before[i] = men_[i].pos;
    }
    for (Man &man : men_) {
        if (!man.dead && battle.unit(man.unit).state != UnitState::Gone) {
            act(man, sights_[man.unit], seconds, dt, delay);
        }
    }
    separate();
    holdBounds(dt);
    for (std::size_t i = 0; i < men_.size(); ++i) {
        men_[i].pos = before[i] + capped(men_[i].pos - before[i], mostStep);
    }
}

void SoldierLayer::tick(const Battle &battle, std::span<const Event> events) {
    const std::size_t known = bands_.size();
    cues_.clear();
    if (bands_.size() < battle.units().size()) {
        bands_.resize(battle.units().size());
    }
    for (Man &man : men_) {
        man.prev = man.pos;
        man.prevFacing = man.facing;
        man.prevClock = man.clock;
    }
    for (const Event &event : events) {
        apply(battle, event, known);
    }
    for (const Unit &unit : battle.units()) {
        settle(battle, unit);
        Band &band = bands_[unit.id];
        const bool calm = unit.contacts.empty() && !routedState(unit.state) && band.rallyAge < 0.f;
        band.calmSec = calm ? band.calmSec + kTickSeconds : 0.f;
        float bend = 0.f;
        const float ridden = length(unit.pos - unit.prevPos);
        if (unit.formation == Formation::Column && ridden > 0.5f) {
            bend = std::clamp(angDiff(unit.facing, unit.prevFacing) / ridden, -kSharpestBend, kSharpestBend);
        }
        band.bend += (bend - band.bend) * kBendEase;
        band.wasClear = band.clear;
        band.clear = std::clamp(band.clear + (shown(unit) ? kFogEase : -kFogEase), 0.f, 1.f);
    }
    renumber(battle);
    const float dt = kTickSeconds / static_cast<float>(kSoldierSubsteps);
    for (int step = 0; step < kSoldierSubsteps; ++step) {
        const float delay = kTickShow * static_cast<float>(step) / static_cast<float>(kSoldierSubsteps);
        substep(battle, static_cast<float>(step + 1) / static_cast<float>(kSoldierSubsteps), dt, delay);
        if (step == 0) {
            for (const Unit &unit : battle.units()) {
                if (unit.state != UnitState::Gone) {
                    forceFalls(battle, unit, delay);
                }
            }
        }
    }
    renumber(battle);
    for (Band &band : bands_) {
        if (band.rallyAge >= 0.f) {
            band.calmSec = 0.f;
            band.rallyAge += kTickSeconds;
            if (band.rallyAge > tuning_.gatherSec + tuning_.reformSec) {
                band.rallyAge = -1.f;
            }
        }
    }
    for (FallenSoldier &body : bodies_) {
        body.pos = body.pos + body.vel * kTickSeconds;
        body.vel = body.vel * 0.6f;
        if (length(body.vel) < 0.05f) {
            body.vel = {};
        }
        body.age += kTickSeconds;
    }
    for (Stray &stray : strays_) {
        stray.prev = stray.pos;
        stray.prevPhase = stray.phase;
        stray.pos = stray.pos + stray.vel * kTickSeconds;
        const float stride =
            mountedFigure(stray.figure) || stray.figure == Figure::Horse ? kStrideRunHorse : kStrideRunFoot;
        stray.phase += length(stray.vel) * kTickSeconds / stride;
        stray.age += kTickSeconds;
    }
    std::erase_if(strays_, [](const Stray &stray) { return stray.age >= stray.life; });
}

// ---- For drawing ----------------------------------------------------------------------------------------------

void SoldierLayer::layout(const Battle &battle, float alpha, std::vector<SoldierPose> &out) const {
    alpha = std::clamp(alpha, 0.f, 1.f);
    const auto wrap = [](float phase) { return phase - std::floor(phase); };
    for (const Man &man : men_) {
        const Band &band = bands_[man.unit];
        const float clear = band.wasClear + (band.clear - band.wasClear) * alpha;
        if (clear <= 0.f) {
            continue;
        }
        SoldierPose pose;
        pose.alpha = clear;
        pose.unit = man.unit;
        pose.pos = man.prev + (man.pos - man.prev) * alpha;
        pose.facing = man.prevFacing + angDiff(man.facing, man.prevFacing) * alpha;
        pose.side = man.side;
        pose.kind = man.kind;
        pose.figure = man.figure;
        pose.clip = man.clip;
        pose.speed = length(man.vel);
        const ClipInfo &info = clipInfo(man.clip);
        if (info.loop) {
            pose.moment =
                wrap(man.clock >= man.prevClock ? man.prevClock + (man.clock - man.prevClock) * alpha : man.clock);
        } else {
            pose.moment = std::clamp((man.clock - (1.f - alpha) * kTickShow) / info.seconds, 0.f, 1.f);
        }
        pose.shade = (0.92f + 0.16f * soldierNoise(man.id, 0, 21)) *
                     (battle.unit(man.unit).state == UnitState::Routing ? 0.9f : 1.f);
        out.push_back(pose);
    }
    for (const Stray &stray : strays_) {
        SoldierPose pose;
        pose.pos = stray.prev + (stray.pos - stray.prev) * alpha;
        pose.facing = stray.facing;
        pose.side = stray.side;
        pose.kind =
            stray.figure == Figure::Horse || mountedFigure(stray.figure) ? SoldierKind::Cavalry : SoldierKind::Samurai;
        pose.figure = stray.figure;
        pose.clip = stray.clip;
        pose.moment = wrap(stray.prevPhase + (stray.phase - stray.prevPhase) * alpha);
        pose.speed = length(stray.vel);
        pose.shade = stray.shade;
        pose.alpha = std::clamp((stray.life - stray.age) / 8.f, 0.f, 1.f);
        out.push_back(pose);
    }
}

UnitId SoldierLayer::pick(const Battle &battle, Vec2 world, float radius, float alpha) const {
    UnitId best = kNoUnit;
    float bestDistance = radius;
    for (const Man &man : men_) {
        if (battle.unit(man.unit).state == UnitState::Gone || !shown(battle.unit(man.unit))) {
            continue;
        }
        const float distance = length(man.prev + (man.pos - man.prev) * alpha - world);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = man.unit;
        }
    }
    return best;
}

std::uint64_t SoldierLayer::hash() const {
    std::uint64_t hash = 1469598103934665603ull;
    mixBits(hash, static_cast<float>(men_.size()));
    for (const Man &man : men_) {
        for (const float value : {man.pos.x, man.pos.y, man.vel.x, man.vel.y, man.facing, man.clock,
                                  static_cast<float>(man.clip), static_cast<float>(man.foe)}) {
            mixBits(hash, value);
        }
    }
    for (const FallenSoldier &body : bodies_) {
        mixBits(hash, body.pos.x);
        mixBits(hash, body.pos.y);
        mixBits(hash, body.age);
    }
    return hash;
}

std::size_t SoldierLayer::soldiersOf(UnitId unit) const {
    return static_cast<std::size_t>(
        std::count_if(men_.begin(), men_.end(), [unit](const Man &man) { return man.unit == unit; }));
}

std::size_t SoldierLayer::duelling() const {
    return static_cast<std::size_t>(
        std::count_if(men_.begin(), men_.end(), [](const Man &man) { return man.foe != 0; }));
}

} // namespace tq
