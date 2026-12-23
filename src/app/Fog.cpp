#include "app/Fog.h"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <algorithm>
#include <cmath>

namespace tq {
namespace {

constexpr float kClearPerSec = 3.f;
constexpr float kGatherPerSec = 0.8f;
constexpr float kThickest = 0.62f;
constexpr sf::Color kMist{104, 104, 96};

} // namespace

std::vector<Event> shownEvents(const Battle &battle, std::span<const Event> events) {
    const auto known = [&](UnitId id) { return id < battle.units().size() && shown(battle.unit(id)); };
    std::vector<Event> kept;
    kept.reserve(events.size());
    for (const Event &event : events) {
        if (event.a == kNoUnit || known(event.a) || (event.b != kNoUnit && known(event.b))) {
            kept.push_back(event);
        }
    }
    return kept;
}

void FogView::reset() {
    cols_ = 0;
    rows_ = 0;
    slice_ = 0;
    goal_.clear();
    now_.clear();
}

void FogView::setUp(const Battle &battle) {
    const MapDef &map = battle.scenario().map;
    cols_ = std::max(1, static_cast<int>(std::ceil(map.width / kCell)));
    rows_ = std::max(1, static_cast<int>(std::ceil(map.height / kCell)));
    const std::size_t count = static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    goal_.assign(count, 1.f);
    now_.assign(count, 1.f);
    pixels_.assign(count * 4, 0);
    texture_.reset();
}

void FogView::update(const Battle &battle, float dt) {
    if (battle.scenario().fog.sight <= 0.f) {
        reset();
        return;
    }
    const bool fresh = cols_ == 0;
    if (fresh) {
        setUp(battle);
    }
    for (int row = fresh ? 0 : slice_; row < rows_; row += fresh ? 1 : kSlices) {
        for (int col = 0; col < cols_; ++col) {
            const Vec2 centre{(static_cast<float>(col) + 0.5f) * kCell, (static_cast<float>(row) + 0.5f) * kCell};
            goal_[static_cast<std::size_t>(row * cols_ + col)] = battle.inSight(centre) ? 0.f : 1.f;
        }
    }
    slice_ = (slice_ + 1) % kSlices;
    for (std::size_t i = 0; i < now_.size(); ++i) {
        const float step = (goal_[i] < now_[i] ? kClearPerSec : kGatherPerSec) * dt;
        now_[i] = fresh ? goal_[i] : now_[i] + std::clamp(goal_[i] - now_[i], -step, step);
    }
    // One pass of averaging takes the grid out of the edge.
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            float sum = 0.f;
            float weight = 0.f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int x = std::clamp(col + dx, 0, cols_ - 1);
                    const int y = std::clamp(row + dy, 0, rows_ - 1);
                    const float share = (dx == 0 ? 2.f : 1.f) * (dy == 0 ? 2.f : 1.f);
                    sum += now_[static_cast<std::size_t>(y * cols_ + x)] * share;
                    weight += share;
                }
            }
            const std::size_t at = static_cast<std::size_t>(row * cols_ + col) * 4;
            pixels_[at] = kMist.r;
            pixels_[at + 1] = kMist.g;
            pixels_[at + 2] = kMist.b;
            pixels_[at + 3] = static_cast<std::uint8_t>(std::lround(255.f * kThickest * sum / weight));
        }
    }
    stale_ = true;
}

void FogView::draw(sf::RenderTarget &target, const sf::Transform &place) {
    if (cols_ == 0) {
        return;
    }
    if (!texture_) {
        texture_.emplace();
        if (!texture_->resize({static_cast<unsigned>(cols_), static_cast<unsigned>(rows_)})) {
            texture_.reset();
            return;
        }
        texture_->setSmooth(true);
    }
    if (stale_) {
        texture_->update(pixels_.data());
        stale_ = false;
    }
    sf::RectangleShape sheet({static_cast<float>(cols_) * kCell, static_cast<float>(rows_) * kCell});
    sheet.setTexture(&*texture_);
    sf::RenderStates states;
    states.transform = place;
    target.draw(sheet, states);
}

float FogView::at(Vec2 point) const {
    if (cols_ == 0) {
        return 0.f;
    }
    const int col = std::clamp(static_cast<int>(point.x / kCell), 0, cols_ - 1);
    const int row = std::clamp(static_cast<int>(point.y / kCell), 0, rows_ - 1);
    return now_[static_cast<std::size_t>(row * cols_ + col)];
}

} // namespace tq
