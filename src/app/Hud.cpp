#include "app/Hud.h"

#include "app/SoldierAtlas.h"

#include "app/TextCache.h"
#include "app/TextStyle.h"
#include "core/rules/Constants.h"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Sprite.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>
#include <string>

namespace tq {
namespace {

sf::Color rgb(unsigned hex, unsigned alpha = 255) {
    return {static_cast<std::uint8_t>((hex >> 16) & 255), static_cast<std::uint8_t>((hex >> 8) & 255),
            static_cast<std::uint8_t>(hex & 255), static_cast<std::uint8_t>(alpha)};
}

const sf::Color kPaper = rgb(0xeee3cc);
const sf::Color kGold = rgb(0xcfaa5c);
const sf::Color kMuted = rgb(0xa8957f);
const sf::Color kLacquer = rgb(0x1e1411);
const sf::Color kLacquer2 = rgb(0x291b16);
const sf::Color kLacquer3 = rgb(0x35241d);
const sf::Color kRule = rgb(0x4b352a);
const sf::Color kCinnabar = rgb(0xa8382a);
const sf::Color kInk = rgb(0x2a221b);
const sf::Color kSilk = rgb(0xebdfc3);
const sf::Color kMing = rgb(0xe48a72);
const sf::Color kJp = rgb(0xa9b8d8);
const sf::Color kOk = rgb(0x86ad80);
const sf::Color kWarn = rgb(0xd8a748);
const sf::Color kBad = rgb(0xdd6249);
const sf::Color kFlee = rgb(0x958677);
const sf::Color kAsh = rgb(0x8aa0b8);
const sf::Color kCream = rgb(0xf6e2b4);

unsigned fontPx(float logical, float scale) {
    const long rounded = std::lround(static_cast<double>(logical) * static_cast<double>(scale));
    return rounded > 1 ? static_cast<unsigned>(rounded) : 1u;
}

std::string speedText(float speed) {
    std::ostringstream out;
    if (std::fabs(speed - std::round(speed)) < 0.05f) {
        out << static_cast<int>(std::lround(speed));
    } else {
        out.setf(std::ios::fixed);
        out.precision(1);
        out << static_cast<double>(speed);
    }
    out << "\u00d7";
    return out.str();
}

sf::Color stateColor(UnitState state) {
    switch (state) {
    case UnitState::Wavering:
        return kWarn;
    case UnitState::Broken:
        return kBad;
    case UnitState::Routing:
        return kFlee;
    case UnitState::Steady:
    case UnitState::Gone:
        return kOk;
    }
    return kOk;
}

sf::Color tagColor(TagInk ink) {
    switch (ink) {
    case TagInk::Hot:
        return kMing;
    case TagInk::Warn:
        return kWarn;
    case TagInk::Bad:
        return kBad;
    case TagInk::Ok:
        return kOk;
    case TagInk::Plain:
        return kPaper;
    }
    return kPaper;
}

sf::Color windInk(Wind wind) {
    const Rgba color = windColor(wind);
    return {color.r, color.g, color.b};
}

sf::Color gradeColor(Grade grade) {
    switch (grade) {
    case Grade::Decisive:
        return kGold;
    case Grade::Minor:
        return kOk;
    case Grade::Pyrrhic:
        return kWarn;
    case Grade::Defeat:
    case Grade::None:
        return kBad;
    }
    return kBad;
}

sf::Color verdictColor(Verdict verdict) {
    const PreviewPaint paint = previewPaint(verdict);
    return rgb(static_cast<unsigned>(paint.color.r) << 16 | static_cast<unsigned>(paint.color.g) << 8 | paint.color.b,
               255);
}

sf::Color figureColor(ModRow::Ink ink) {
    switch (ink) {
    case ModRow::Ink::Cinnabar:
        return kCinnabar;
    case ModRow::Ink::Ash:
        return kAsh;
    case ModRow::Ink::Note:
        return kWarn;
    case ModRow::Ink::Plain:
        return kPaper;
    }
    return kPaper;
}

struct Pen {
    sf::RenderTarget *target = nullptr;
    float ox = 0.f;
    float oy = 0.f;
    float scale = 1.f;
    const sf::Font *body = nullptr;
    const sf::Font *title = nullptr;
    bool titleBold = false;
    // Lays out without drawing, to learn how tall something will be.
    bool silent = false;

    sf::Vector2f px(float x, float y) const { return {std::round(ox + x * scale), std::round(oy + y * scale)}; }

    void fill(float x, float y, float w, float h, sf::Color color) const {
        if (silent) {
            return;
        }
        const sf::Vector2f a = px(x, y);
        const sf::Vector2f b = px(x + w, y + h);
        const float width = std::max(1.f, b.x - a.x);
        const float height = std::max(1.f, b.y - a.y);
        sf::RectangleShape shape({width, height});
        shape.setPosition(a);
        shape.setFillColor(color);
        target->draw(shape);
    }

    void stroke(float x, float y, float w, float h, sf::Color color) const {
        if (silent) {
            return;
        }
        const sf::Vector2f a = px(x, y);
        const sf::Vector2f b = px(x + w, y + h);
        const float right = std::max(a.x + 1.f, b.x);
        const float bottom = std::max(a.y + 1.f, b.y);
        sf::RectangleShape top({right - a.x, 1.f});
        top.setPosition(a);
        top.setFillColor(color);
        target->draw(top);
        sf::RectangleShape edge({1.f, bottom - a.y});
        edge.setPosition(a);
        edge.setFillColor(color);
        target->draw(edge);
        edge.setPosition({right - 1.f, a.y});
        target->draw(edge);
        sf::RectangleShape low({right - a.x, 1.f});
        low.setPosition({a.x, bottom - 1.f});
        low.setFillColor(color);
        target->draw(low);
    }

    float measure(const sf::Font &font, std::string_view text, unsigned size, bool bold) const {
        return textBounds(font, size, bold, text).size.x;
    }

    void text(const sf::Font &font, std::string_view value, float size, float x, float y, sf::Color color, bool bold,
              float align = 0.f) const {
        if (silent) {
            return;
        }
        const unsigned pixels = fontPx(size, scale);
        const sf::FloatRect bounds = textBounds(font, pixels, bold, value);
        const sf::Vector2f snapped = px(x, y);
        float left = snapped.x;
        if (align > 0.f) {
            left -= std::round(bounds.size.x * align);
        }
        drawText(*target, font, pixels, bold, value, color, {left, snapped.y}, {bounds.position.x, bounds.position.y},
                 {1.f, 1.f});
    }

    std::vector<std::string> wrap(const sf::Font &font, std::string_view value, float size, float maxLogical,
                                  bool bold) const {
        const unsigned pixels = fontPx(size, scale);
        return wrapText(font, value, pixels, std::max(8.f, maxLogical * scale), bold);
    }
};

float bannerAlpha(float age, bool reduced) {
    const float stretch = reduced ? 1.5f : 1.f;
    const float fadeIn = 0.35f * stretch;
    const float hold = 2.5f * stretch;
    const float fadeOut = 0.7f * stretch;
    if (age < 0.f || age >= fadeIn + hold + fadeOut) {
        return 0.f;
    }
    if (age < fadeIn) {
        return age / fadeIn;
    }
    if (age < fadeIn + hold) {
        return 1.f;
    }
    return 1.f - (age - fadeIn - hold) / fadeOut;
}

} // namespace

void Hud::reset() {
    journal_.reset();
    hits_.clear();
    armed_.reset();
    shownBanner_ = 0;
    bannerStart_ = 0.f;
}

void Hud::note(const Battle &battle, const StringTable &strings, std::span<const Event> events) {
    journal_.append(battle, strings, events);
}

Hud::Input Hud::handle(const PointerSample &sample) {
    Input input;
    if (sample.type == PointerSample::Type::Move || sample.button != kPointerLeft) {
        return input;
    }
    const Hit *found = nullptr;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (sample.x >= it->x && sample.y >= it->y && sample.x < it->x + it->w && sample.y < it->y + it->h) {
            found = &(*it);
            break;
        }
    }
    if (sample.type == PointerSample::Type::Down) {
        if (found != nullptr) {
            armed_ = found->action;
            input.consumed = true;
        } else {
            armed_.reset();
        }
        return input;
    }
    if (armed_ && found != nullptr && found->action == *armed_) {
        input.consumed = true;
        input.action = *armed_;
    }
    armed_.reset();
    return input;
}

namespace {

// The unit card portrait box and description text (V4).
constexpr float kPortraitW = 72.f;
constexpr float kPortraitH = 88.f;
constexpr float kDescSize = 12.f;
constexpr float kDescLine = 16.f;

// A finished portrait fills the box keeping its aspect; otherwise the unit type's figure from the soldier atlas
// stands on a paper ground as a placeholder.
void drawPortrait(const Pen &pen, const HudFrame &frame, const UnitType *type, float x, float y) {
    pen.fill(x, y, kPortraitW, kPortraitH, rgb(0xe4d7b8));
    if (type != nullptr) {
        const sf::Texture *texture = nullptr;
        sf::IntRect rect;
        if (frame.portraits != nullptr) {
            const auto found = frame.portraits->find(type->id);
            if (found != frame.portraits->end() && found->second != nullptr) {
                texture = found->second;
                rect = {{0, 0}, {static_cast<int>(texture->getSize().x), static_cast<int>(texture->getSize().y)}};
            }
        }
        if (texture == nullptr && frame.soldierAtlas != nullptr) {
            texture = frame.soldierAtlas;
            const SoldierKind kind = type->general ? SoldierKind::General : soldierKind(*type);
            rect = SoldierAtlas::cell(atlasRow(type->side, kind, 2), kFrameIdle);
        }
        if (texture != nullptr && rect.size.x > 0 && rect.size.y > 0) {
            const float fit = std::min((kPortraitW - 4.f) / static_cast<float>(rect.size.x),
                                       (kPortraitH - 4.f) / static_cast<float>(rect.size.y));
            const float w = static_cast<float>(rect.size.x) * fit;
            const float h = static_cast<float>(rect.size.y) * fit;
            sf::Sprite sprite(*texture, rect);
            sprite.setPosition(pen.px(x + (kPortraitW - w) * 0.5f, y + (kPortraitH - h) * 0.5f));
            sprite.setScale({fit * pen.scale, fit * pen.scale});
            pen.target->draw(sprite);
        }
    }
    pen.stroke(x, y, kPortraitW, kPortraitH, kRule);
}

} // namespace

void Hud::draw(sf::RenderTarget &target, const HudFrame &frame) {
    if (frame.battle == nullptr || frame.orders == nullptr || frame.strings == nullptr || frame.body == nullptr ||
        frame.title == nullptr || frame.speeds == nullptr) {
        return;
    }
    const Battle &battle = *frame.battle;
    const OrderState &orders = *frame.orders;
    const StringTable &strings = *frame.strings;
    Pen pen;
    pen.target = &target;
    pen.ox = frame.originX;
    pen.oy = frame.originY;
    pen.scale = frame.scale > 0.f ? frame.scale : 1.f;
    pen.body = frame.body;
    pen.title = frame.title;
    pen.titleBold = frame.titleBold;
    hits_.clear();

    const auto click = [&](HudAction action, float x, float y, float w, float h) {
        if (pen.silent) {
            return;
        }
        hits_.push_back(Hit{action, x, y, w, h});
    };
    const auto button = [&](float x, float y, float w, float h, std::string_view label, HudAction action, bool enabled,
                            bool pressed, bool accent) {
        sf::Color fill = pressed ? kGold : kLacquer3;
        sf::Color ink = pressed ? kLacquer : kPaper;
        if (accent && enabled) {
            fill = kCinnabar;
            ink = kCream;
        }
        if (!enabled) {
            fill = rgb(0x35241d, 120);
            ink = rgb(0xeee3cc, 120);
        }
        pen.fill(x, y, w, h, fill);
        pen.stroke(x, y, w, h, pressed ? kGold : kRule);
        pen.text(*pen.body, label, 13.f, x + w * 0.5f, y + 6.f, ink, false, 0.5f);
        if (enabled && action != HudAction::None) {
            click(action, x, y, w, h);
        }
    };

    pen.fill(0.f, 0.f, 1600.f, 54.f, kLacquer);
    pen.fill(0.f, 54.f, 16.f, 946.f, kLacquer);
    pen.fill(1234.f, 54.f, 366.f, 946.f, kLacquer);
    pen.fill(16.f, 988.f, 1218.f, 12.f, kLacquer);
    pen.stroke(16.f, 54.f, 1218.f, 934.f, kRule);

    const TextStyle titleStyle = textStyle(strings.language, TextRole::Title);
    const sf::Font &titleFont = titleStyle.face == FontFace::Brush ? *pen.title : *pen.body;
    const bool titleBold = titleStyle.bold;
    pen.text(titleFont, strings.text("ui.battle"), 32.f, 16.f, 8.f, kGold, titleBold);
    const float titleWidth =
        pen.measure(titleFont, strings.text("ui.battle"), fontPx(32.f, pen.scale), titleBold) / pen.scale;
    pen.text(*pen.body, strings.text("ui.subtitle"), 12.f, 28.f + titleWidth, 22.f, kMuted, false);
    // The phase and clock columns sit at the prototype's x unless a longer translation pushes them right. The phase
    // column is as wide as its longest name, so the clock does not move when the phase changes.
    const float subtitleEnd =
        28.f + titleWidth +
        pen.measure(*pen.body, strings.text("ui.subtitle"), fontPx(12.f, pen.scale), false) / pen.scale;
    const float phaseX = std::max(430.f, subtitleEnd + 20.f);
    float phaseW = pen.measure(*pen.body, strings.text("ui.phase"), fontPx(11.f, pen.scale), false) / pen.scale;
    for (int index = 0; index <= lastPhase(battle.scenario()); ++index) {
        const std::string name = phaseName(strings, battle.scenario(), index);
        phaseW = std::max(phaseW, pen.measure(titleFont, name, fontPx(20.f, pen.scale), titleBold) / pen.scale);
    }
    const float clockX = std::max(560.f, phaseX + phaseW + 24.f);

    pen.text(*pen.body, strings.text("ui.phase"), 11.f, phaseX, 8.f, kMuted, false);
    const int phase = battle.phase();
    pen.text(titleFont, phaseName(strings, battle.scenario(), phase), 20.f, phaseX, 24.f, kPaper, titleBold);

    const float seconds = battle.isOver() ? battle.battleSeconds() : displaySeconds(battle.tick(), frame.alpha);
    const std::string shichen = formatShichen(strings, frame.startClock, seconds);
    pen.text(*pen.body, shichen, 11.f, clockX, 8.f, kMuted, false);
    pen.text(*pen.body, formatClock(seconds), 17.f, clockX, 26.f, kPaper, false);

    const bool ended = battle.isOver();
    const char *runKey = "ui.pause";
    if (!ended && phase == 0) {
        runKey = "ui.start";
    } else if (!ended && !frame.running) {
        runKey = "ui.resume";
    }
    const std::string runLabel = strings.text(runKey) + " " + strings.text("ui.key.space");
    float cursor = 1584.f;
    const auto place = [&](float width) {
        cursor -= width;
        const float x = cursor;
        cursor -= 6.f;
        return x;
    };
    const float restartW = 64.f;
    const float soundW = std::max(
        40.f, pen.measure(*pen.body, strings.text("ui.sound"), fontPx(13.f, pen.scale), false) / pen.scale + 16.f);
    const float speedW = 46.f;
    const float runW =
        std::max(88.f, pen.measure(*pen.body, runLabel, fontPx(13.f, pen.scale), false) / pen.scale + 22.f);
    const float settingsW = std::max(
        64.f, pen.measure(*pen.body, strings.text("ui.settings"), fontPx(13.f, pen.scale), false) / pen.scale + 22.f);
    button(place(restartW), 12.f, restartW, 30.f, strings.text("ui.restart"), HudAction::Restart, true, false, false);
    button(place(settingsW), 12.f, settingsW, 30.f, strings.text("ui.settings"), HudAction::ToggleSettings, true,
           settingsOpen_, false);
    button(place(soundW), 12.f, soundW, 30.f, strings.text("ui.sound"), HudAction::ToggleSound, true, !frame.muted,
           false);
    const std::vector<float> &speeds = *frame.speeds;
    const int speedCount = std::min(4, static_cast<int>(speeds.size()));
    cursor -= speedW * static_cast<float>(speedCount);
    const float speedX = cursor;
    cursor -= 6.f;
    for (int index = 0; index < speedCount; ++index) {
        const float x = speedX + speedW * static_cast<float>(index);
        const bool pressed = std::fabs(frame.speed - speeds[static_cast<std::size_t>(index)]) < 0.02f;
        constexpr HudAction kActions[] = {HudAction::Speed0, HudAction::Speed1, HudAction::Speed2, HudAction::Speed3};
        const HudAction action = kActions[index];
        button(x, 12.f, speedW, 30.f, speedText(speeds[static_cast<std::size_t>(index)]), action, true, pressed, false);
    }
    button(place(runW), 12.f, runW, 30.f, runLabel, HudAction::ToggleRun, !ended, false, false);

    const float panelX = 1248.f;
    const float panelW = 336.f;
    const float innerX = panelX + 14.f;
    const float innerW = panelW - 28.f;
    float y = 55.f;
    const auto cardOpen = [&](float height) {
        pen.fill(panelX, y, panelW, height, kLacquer2);
        pen.stroke(panelX, y, panelW, height, kRule);
        y += 12.f;
    };
    const auto cardClose = [&](float top, float height) { y = top + height + 10.f; };
    const auto heading = [&](std::string_view label) {
        pen.text(*pen.body, label, 12.f, innerX, y, kGold, false);
        y += 22.f;
    };

    const std::string objective = strings.text(journal_.objectiveKey());
    const auto objectiveLines = pen.wrap(*pen.body, objective, 13.5f, innerW, false);
    const float ordersH = 12.f + 22.f + 18.f * static_cast<float>(objectiveLines.size()) + 8.f;
    const float ordersTop = y;
    cardOpen(ordersH);
    heading(strings.text("ui.orders"));
    for (const std::string &line : objectiveLines) {
        pen.text(*pen.body, line, 13.5f, innerX, y, kPaper, false);
        y += 18.f;
    }
    cardClose(ordersTop, ordersH);

    // One box a volley, filled while it is still there.
    const auto drawPips = [&](float x, float top, float size, int left, int count) {
        for (int index = 0; index < count; ++index) {
            const float at = x + static_cast<float>(index) * (size + 4.f);
            pen.fill(at, top, size, size, index < left ? kGold : rgb(0x160e0b));
            pen.stroke(at, top, size, size, index < left ? kGold : kFlee);
        }
    };

    const RosterCard roster = rosterCard(strings, battle, orders);
    float rosterH = 12.f + 22.f + 8.f;
    if (roster.mode == RosterCard::Mode::Empty) {
        const auto empty = pen.wrap(*pen.body, strings.text("ui.roster_empty"), 13.f, innerW, false);
        rosterH += 18.f * static_cast<float>(std::max<std::size_t>(1, empty.size()));
    } else if (roster.mode == RosterCard::Mode::One) {
        rosterH += 42.f + 40.f + (roster.horse ? 20.f : 0.f) + (roster.ammoMax > 0 ? 20.f : 0.f);
        float rows = roster.tags.empty() ? 0.f : 1.f;
        float tagX = 0.f;
        for (const RosterTag &tag : roster.tags) {
            const float tw = pen.measure(*pen.body, tag.text, fontPx(11.5f, pen.scale), false) / pen.scale + 12.f;
            if (tagX > 0.f && tagX + tw > innerW) {
                tagX = 0.f;
                rows += 1.f;
            }
            tagX += tw + 5.f;
        }
        rosterH += 20.f * rows;
        if (!roster.description.empty()) {
            const auto lines = pen.wrap(*pen.body, roster.description, kDescSize, innerW - kPortraitW - 10.f, false);
            rosterH += 8.f + std::max(kPortraitH, kDescLine * static_cast<float>(lines.size())) + 4.f;
        }
    } else {
        rosterH += 20.f + 28.f * static_cast<float>(std::min<std::size_t>(roster.rows.size(), 4));
    }
    if (roster.showOrders) {
        rosterH += 6.f + 28.f + 6.f + 28.f;
    }
    const float rosterTop = y;
    cardOpen(rosterH);
    heading(strings.text("ui.roster"));
    if (roster.mode == RosterCard::Mode::Empty) {
        const auto empty = pen.wrap(*pen.body, strings.text("ui.roster_empty"), 13.f, innerW, false);
        for (const std::string &line : empty) {
            pen.text(*pen.body, line, 13.f, innerX, y, kMuted, false);
            y += 18.f;
        }
    } else if (roster.mode == RosterCard::Mode::One) {
        const sf::Color chip = roster.general ? kGold : kCinnabar;
        const sf::Color glyphInk = roster.general ? kCinnabar : kCream;
        pen.fill(innerX, y, 34.f, 34.f, chip);
        pen.text(titleFont, roster.glyph, 22.f, innerX + 17.f, y + 4.f, glyphInk, titleBold, 0.5f);
        pen.text(*pen.body, roster.name, 15.f, innerX + 44.f, y, kPaper, false);
        pen.text(*pen.body, roster.typeLine, 12.f, innerX + 44.f, y + 18.f, kMuted, false);
        const float stateW = pen.measure(*pen.body, roster.state, fontPx(12.f, pen.scale), false) / pen.scale + 16.f;
        pen.stroke(innerX + innerW - stateW, y, stateW, 20.f, stateColor(roster.stateKind));
        pen.text(*pen.body, roster.state, 12.f, innerX + innerW - stateW * 0.5f, y + 2.f, stateColor(roster.stateKind),
                 false, 0.5f);
        y += 42.f;
        float labelW = 0.f;
        const auto widen = [&](const char *key) {
            const float width = pen.measure(*pen.body, strings.text(key), fontPx(12.f, pen.scale), false) / pen.scale;
            labelW = std::max(labelW, width);
        };
        widen("ui.men");
        widen("ui.morale");
        if (roster.horse) {
            widen("ui.stamina");
        }
        if (roster.ammoMax > 0) {
            widen("ui.ammo");
        }
        const float meterX = std::max(40.f, labelW + 8.f);
        const float meterW = innerW - 82.f - meterX;
        const auto meter = [&](std::string_view label, float fraction, const std::string &value, sf::Color bar) {
            pen.text(*pen.body, label, 12.f, innerX, y, kMuted, false);
            pen.fill(innerX + meterX, y + 6.f, meterW, 6.f, rgb(0x160e0b));
            pen.fill(innerX + meterX, y + 6.f, meterW * fraction, 6.f, bar);
            pen.text(*pen.body, value, 12.f, innerX + innerW, y, kPaper, false, 1.f);
            y += 20.f;
        };
        meter(strings.text("ui.men"), roster.menFraction, roster.menText, kPaper);
        meter(strings.text("ui.morale"), roster.moraleFraction, roster.moraleText, stateColor(roster.stateKind));
        if (roster.horse) {
            meter(strings.text("ui.stamina"), roster.staminaFraction, roster.staminaText, windInk(roster.wind));
        }
        if (roster.ammoMax > 0) {
            const bool empty = roster.ammo <= 0;
            pen.text(*pen.body, strings.text("ui.ammo"), 12.f, innerX, y, kMuted, false);
            drawPips(innerX + meterX, y + 4.f, 10.f, roster.ammo, roster.ammoMax);
            pen.text(*pen.body, roster.ammoText, 12.f, innerX + innerW, y, empty ? kBad : kPaper, false, 1.f);
            y += 20.f;
        }
        float tagX = innerX;
        for (const RosterTag &tag : roster.tags) {
            const float tw = pen.measure(*pen.body, tag.text, fontPx(11.5f, pen.scale), false) / pen.scale + 12.f;
            if (tagX > innerX && tagX + tw > innerX + innerW) {
                tagX = innerX;
                y += 20.f;
            }
            pen.fill(tagX, y, tw, 16.f, rgb(0x1a110e));
            pen.stroke(tagX, y, tw, 16.f, kRule);
            pen.text(*pen.body, tag.text, 11.5f, tagX + 6.f, y + 1.f, tagColor(tag.ink), false);
            tagX += tw + 5.f;
        }
        if (!roster.tags.empty()) {
            y += 20.f;
        }
        if (!roster.description.empty()) {
            y += 8.f;
            const UnitType *shown =
                roster.unit < battle.units().size() ? &battle.typeOf(battle.unit(roster.unit)) : nullptr;
            drawPortrait(pen, frame, shown, innerX, y);
            const auto lines = pen.wrap(*pen.body, roster.description, kDescSize, innerW - kPortraitW - 10.f, false);
            float lineY = y;
            for (const std::string &line : lines) {
                pen.text(*pen.body, line, kDescSize, innerX + kPortraitW + 10.f, lineY, kPaper, false);
                lineY += kDescLine;
            }
            y += std::max(kPortraitH, kDescLine * static_cast<float>(lines.size())) + 4.f;
        }
    } else {
        pen.text(*pen.body, roster.manyHead, 13.f, innerX, y, kMuted, false);
        y += 20.f;
        const std::size_t shown = std::min<std::size_t>(roster.rows.size(), 4);
        for (std::size_t index = 0; index < shown; ++index) {
            const RosterCard::Row &row = roster.rows[index];
            const sf::Color chip = row.general ? kGold : kCinnabar;
            pen.fill(innerX, y, 22.f, 22.f, chip);
            pen.text(titleFont, row.glyph, 14.f, innerX + 11.f, y + 3.f, row.general ? kCinnabar : kCream, titleBold,
                     0.5f);
            pen.text(*pen.body, row.name, 13.f, innerX + 30.f, y + 3.f, kPaper, false);
            pen.text(*pen.body, row.state, 12.f, innerX + innerW, y + 3.f, stateColor(row.stateKind), false, 1.f);
            // The horses' wind under the name, and the volleys left beside the state.
            if (row.horse) {
                pen.fill(innerX + 30.f, y + 21.f, 90.f, 3.f, rgb(0x160e0b));
                pen.fill(innerX + 30.f, y + 21.f, 90.f * row.staminaFraction, 3.f, windInk(row.wind));
            }
            const float stateW = pen.measure(*pen.body, row.state, fontPx(12.f, pen.scale), false) / pen.scale;
            drawPips(innerX + innerW - stateW - 10.f - 11.f * static_cast<float>(row.ammoMax), y + 8.f, 7.f, row.ammo,
                     row.ammoMax);
            y += 28.f;
        }
    }
    if (roster.showOrders) {
        y += 6.f;
        const float bw = (innerW - 16.f) / 3.f;
        const auto orderButton = [&](float x, std::string_view label, HudAction action, bool enabled) {
            button(x, y, bw, 28.f, label, action, enabled, false, false);
        };
        orderButton(innerX, strings.text("ui.hold") + " H", HudAction::Hold, true);
        orderButton(innerX + bw + 8.f, strings.text("ui.retreat") + " R", HudAction::Retreat, true);
        orderButton(innerX + (bw + 8.f) * 2.f, strings.text("ui.split") + " F", HudAction::Split, roster.canSplit);
        y += 34.f;
        orderButton(innerX, strings.text("ui.join") + " G", HudAction::Join, roster.canJoin);
        orderButton(innerX + bw + 8.f, strings.text("ui.cancel") + " Esc", HudAction::Cancel, true);
        if (!roster.tactic.empty()) {
            orderButton(innerX + (bw + 8.f) * 2.f, roster.tactic + " T", HudAction::Tactic, true);
        }
    }
    cardClose(rosterTop, rosterH);

    const PreviewCard preview = previewCard(strings, battle, orders);
    if (preview.visible) {
        const float rowH = 16.f;
        const float previewH =
            12.f + 36.f + 28.f + rowH * static_cast<float>(preview.rows.size()) + (preview.confirm ? 44.f : 12.f);
        const float previewTop = y;
        cardOpen(previewH);
        pen.text(*pen.body, preview.title, 12.f, innerX, y, kGold, false);
        pen.text(*pen.body, preview.ratio, 24.f, innerX + innerW, y - 4.f, verdictColor(preview.verdictKind), false,
                 1.f);
        y += 28.f;
        pen.text(titleFont, preview.verdict, 18.f, innerX, y, verdictColor(preview.verdictKind), titleBold);
        y += 28.f;
        for (const ModRow &row : preview.rows) {
            if (row.ink == ModRow::Ink::Note) {
                const auto notes = pen.wrap(*pen.body, row.label, 12.f, innerW, false);
                for (const std::string &note : notes) {
                    pen.text(*pen.body, note, 12.f, innerX, y, kWarn, false);
                    y += rowH;
                }
                continue;
            }
            pen.text(*pen.body, row.label, 12.5f, innerX, y, kPaper, false);
            pen.text(*pen.body, row.figure, 12.5f, innerX + innerW, y, figureColor(row.ink), false, 1.f);
            y += rowH;
        }
        if (preview.confirm) {
            y += 6.f;
            button(innerX, y, innerW, 30.f, strings.text("ui.confirm_attack"), HudAction::ConfirmAttack, true, false,
                   true);
        }
        cardClose(previewTop, previewH);
    }

    const ArmyCard armies = armyCard(strings, battle);
    const float sideLabelW =
        std::max(pen.measure(titleFont, strings.text("side.ming"), fontPx(18.f, pen.scale), titleBold),
                 pen.measure(titleFont, strings.text("side.jp"), fontPx(18.f, pen.scale), titleBold)) /
        pen.scale;
    const float sideW = std::max(36.f, sideLabelW + 10.f);
    const auto mingLines = pen.wrap(*pen.body, armies.ming, 12.f, innerW - sideW, false);
    const auto jpLines = pen.wrap(*pen.body, armies.jp, 12.f, innerW - sideW, false);
    const float armyH = 12.f + 22.f + 22.f + 16.f * static_cast<float>(std::max<std::size_t>(1, mingLines.size())) +
                        22.f + 16.f * static_cast<float>(std::max<std::size_t>(1, jpLines.size())) + 8.f;
    const float armyTop = y;
    cardOpen(armyH);
    heading(strings.text("ui.armies"));
    pen.text(titleFont, strings.text("side.ming"), 18.f, innerX, y, kMing, titleBold);
    pen.fill(innerX + sideW, y + 8.f, innerW - sideW, 6.f, rgb(0x160e0b));
    pen.fill(innerX + sideW, y + 8.f, (innerW - sideW) * armies.mingFraction, 6.f, kMing);
    y += 22.f;
    for (const std::string &line : mingLines) {
        pen.text(*pen.body, line, 12.f, innerX + sideW, y, kMuted, false);
        y += 16.f;
    }
    pen.text(titleFont, strings.text("side.jp"), 18.f, innerX, y, kJp, titleBold);
    pen.fill(innerX + sideW, y + 8.f, innerW - sideW, 6.f, rgb(0x160e0b));
    pen.fill(innerX + sideW, y + 8.f, (innerW - sideW) * armies.jpFraction, 6.f, kJp);
    y += 22.f;
    for (const std::string &line : jpLines) {
        pen.text(*pen.body, line, 12.f, innerX + sideW, y, kMuted, false);
        y += 16.f;
    }
    cardClose(armyTop, armyH);

    struct LegendRow {
        sf::Color swatch;
        std::vector<std::string> lines;
    };
    const auto legend = [&](sf::Color swatch, const char *key) {
        return LegendRow{swatch, pen.wrap(*pen.body, strings.text(key), 12.f, innerW - 28.f, false)};
    };
    std::vector<LegendRow> legends = {legend(rgb(0xb7bf98), "ui.legend.paddy"), legend(rgb(0x6f9a86), "ui.legend.hill"),
                                      legend(rgb(0xcfb48a), "ui.legend.road"), legend(rgb(0xbdb09a), "ui.legend.rout"),
                                      legend(kCinnabar, "ui.legend.frag")};
    if (battle.scenario().fog.sight > 0.f) {
        legends.insert(legends.begin(), legend(rgb(0x8f8c80), "ui.legend.fog"));
    }
    if (!battle.scenario().map.ridges.empty()) {
        legends.insert(legends.begin(), legend(rgb(0x3f5a4a), "ui.legend.ridge"));
    }
    float terrainH = 12.f + 22.f + 10.f;
    for (const LegendRow &row : legends) {
        terrainH += 16.f * static_cast<float>(row.lines.size());
    }
    // With a long unit card and an attack estimate open there is no room for the legend; the log keeps its place.
    constexpr float kLogLeast = 80.f;
    const bool showTerrain = y + kLogLeast + 10.f + terrainH <= 55.f + 932.f;
    const float logTop = y;
    const float logBottom = 55.f + 932.f - (showTerrain ? terrainH + 10.f : 0.f);
    const float logH = std::max(kLogLeast, logBottom - logTop);
    cardOpen(logH);
    heading(strings.text("ui.log"));
    if (journal_.lines().empty()) {
        pen.text(*pen.body, strings.text("end.none"), 12.5f, innerX, y, kMuted, false);
    }
    for (const LogEntry &entry : journal_.lines()) {
        if (y + 16.f > logTop + logH - 8.f) {
            break;
        }
        pen.text(*pen.body, entry.time, 12.f, innerX, y, kMuted, false);
        sf::Color ink = kPaper;
        if (entry.tone == LogTone::Ming) {
            ink = kMing;
        } else if (entry.tone == LogTone::Jp) {
            ink = kJp;
        }
        const auto wrapped = pen.wrap(*pen.body, entry.text, 12.5f, innerW - 46.f, entry.important);
        for (std::size_t index = 0; index < wrapped.size(); ++index) {
            if (y + 16.f > logTop + logH - 8.f) {
                break;
            }
            pen.text(*pen.body, wrapped[index], 12.5f, innerX + 46.f, y, ink, entry.important);
            y += 16.f;
        }
    }
    cardClose(logTop, logH);

    if (showTerrain) {
        const float terrainTop = y;
        cardOpen(terrainH);
        heading(strings.text("ui.terrain"));
        for (const LegendRow &row : legends) {
            pen.fill(innerX, y + 2.f, 18.f, 12.f, row.swatch);
            for (const std::string &line : row.lines) {
                pen.text(*pen.body, line, 12.f, innerX + 28.f, y, kMuted, false);
                y += 16.f;
            }
        }
        cardClose(terrainTop, terrainH);
    }

    const bool intro = introShown(battle, frame.running);
    if (intro || ended) {
        pen.fill(17.f, 55.f, 1216.f, 932.f, rgb(0x100a08, 150));
        const float cardW = intro ? 640.f : 560.f;
        const float cardX = 17.f + (1216.f - cardW) * 0.5f;
        float cardY = 70.f;
        const float textX = cardX + 24.f;
        const float textW = cardW - 48.f;
        const auto labelWidth = [&](const char *key) {
            return pen.measure(*pen.body, strings.text(key), fontPx(13.f, pen.scale), false) / pen.scale + 22.f;
        };
        const auto difficultyName = [&]() -> std::string {
            if (frame.difficulties != nullptr) {
                for (const DifficultyDef &level : *frame.difficulties) {
                    if (level.id == frame.difficulty) {
                        return strings.text(level.nameKey);
                    }
                }
            }
            return {};
        };
        // The difficulty, centred: a label and one button per level, or the level alone when a replay locks it.
        const auto drawDifficultyRow = [&](float &rowY) {
            if (frame.difficulties == nullptr || frame.difficulties->empty()) {
                return;
            }
            const std::string label = strings.text("ui.difficulty");
            const float nameW = pen.measure(*pen.body, label, fontPx(13.f, pen.scale), false) / pen.scale + 10.f;
            if (frame.numberLocked) {
                pen.text(*pen.body, label + " " + difficultyName(), 13.f, cardX + cardW * 0.5f, rowY + 5.f, kInk, false,
                         0.5f);
                rowY += 34.f;
                return;
            }
            const std::size_t count = std::min<std::size_t>(frame.difficulties->size(), 3);
            const float gap = 8.f;
            float choiceW = 72.f;
            for (std::size_t index = 0; index < count; ++index) {
                choiceW = std::max(choiceW, labelWidth((*frame.difficulties)[index].nameKey.c_str()));
            }
            const float total = nameW + (choiceW + gap) * static_cast<float>(count) - gap;
            float x = cardX + (cardW - total) * 0.5f;
            pen.text(*pen.body, label, 13.f, x, rowY + 5.f, kInk, false);
            x += nameW;
            constexpr HudAction kActions[] = {HudAction::Difficulty0, HudAction::Difficulty1, HudAction::Difficulty2};
            for (std::size_t index = 0; index < count; ++index) {
                const DifficultyDef &level = (*frame.difficulties)[index];
                button(x, rowY, choiceW, 28.f, strings.text(level.nameKey), kActions[index], true,
                       level.id == frame.difficulty, false);
                x += choiceW + gap;
            }
            rowY += 34.f;
            for (std::size_t index = 0; index < count; ++index) {
                const DifficultyDef &level = (*frame.difficulties)[index];
                if (level.id != frame.difficulty) {
                    continue;
                }
                for (const std::string &line :
                     pen.wrap(*pen.body, difficultyNote(strings, level), 12.f, textW, false)) {
                    pen.text(*pen.body, line, 12.f, cardX + cardW * 0.5f, rowY, rgb(0x7a6346), false, 0.5f);
                    rowY += 16.f;
                }
            }
            rowY += 4.f;
        };
        // The battle number, centred: a label, the number (click it to type one), and a button that draws another.
        const auto drawNumberRow = [&](float &rowY) {
            const std::string label = strings.text("ui.number");
            const float nameW = pen.measure(*pen.body, label, fontPx(13.f, pen.scale), false) / pen.scale + 10.f;
            const float boxW = 84.f;
            const float drawW = frame.numberLocked ? 0.f : labelWidth("ui.number.new");
            const float gap = frame.numberLocked ? 0.f : 8.f;
            float x = cardX + (cardW - nameW - boxW - gap - drawW) * 0.5f;
            pen.text(*pen.body, label, 13.f, x, rowY + 5.f, kInk, false);
            x += nameW;
            const bool typing = frame.numberTyped.has_value();
            const std::string shown =
                typing ? std::string(*frame.numberTyped) + "_" : std::to_string(frame.battleNumber);
            pen.fill(x, rowY, boxW, 28.f, kCream);
            pen.stroke(x, rowY, boxW, 28.f, typing ? kCinnabar : rgb(0xb9a57c));
            pen.text(*pen.body, shown, 14.f, x + boxW * 0.5f, rowY + 4.f, kInk, false, 0.5f);
            if (!frame.numberLocked) {
                click(HudAction::EditNumber, x, rowY, boxW, 28.f);
                button(x + boxW + gap, rowY, drawW, 28.f, strings.text("ui.number.new"), HudAction::NewBattle, true,
                       false, false);
            }
            rowY += 34.f;
            if (!frame.numberLocked) {
                for (const std::string &line :
                     pen.wrap(*pen.body, strings.text("ui.number.hint"), 12.f, textW, false)) {
                    pen.text(*pen.body, line, 12.f, cardX + cardW * 0.5f, rowY, rgb(0x7a6346), false, 0.5f);
                    rowY += 16.f;
                }
            }
            rowY += 10.f;
        };
        const auto told = [&](const std::string &key) {
            return battle.scenario().breakout.enabled ? "breakout." + key : key;
        };
        const auto drawIntro = [&]() -> float {
            float textY = cardY + 18.f;
            pen.text(*pen.body, strings.text("ui.intro_eyebrow"), 12.f, textX, textY, rgb(0x7a6346), false);
            textY += 18.f;
            pen.text(titleFont, strings.text(battle.scenario().nameKey), 40.f, textX, textY, kCinnabar, titleBold);
            textY += 52.f;
            for (const std::string &line :
                 pen.wrap(*pen.body, strings.text(told("ui.intro_body")), 14.f, textW, false)) {
                pen.text(*pen.body, line, 14.f, textX, textY, kInk, false);
                textY += 20.f;
            }
            pen.text(*pen.body, strings.text("ui.tips_title"), 12.f, textX, textY + 6.f, rgb(0x7a6346), false);
            textY += 26.f;
            for (int tip = 1; tip <= 7; ++tip) {
                const std::string key = "ui.tip." + std::to_string(tip);
                const std::string body = strings.text(tip == 7 ? told(key) : key);
                const auto lines = pen.wrap(*pen.body, body, 13.f, textW - 16.f, false);
                for (std::size_t index = 0; index < lines.size(); ++index) {
                    const std::string shown = index == 0 ? std::string("\u00b7 ") + lines[index] : lines[index];
                    pen.text(*pen.body, shown, 13.f, textX + (index == 0 ? 0.f : 12.f), textY, kInk, false);
                    textY += 18.f;
                }
            }
            pen.text(*pen.body, strings.text("ui.help_title"), 12.f, textX, textY + 4.f, rgb(0x7a6346), false);
            textY += 22.f;
            const char *helpKeys[] = {"ui.help.pick", "ui.help.ground", "ui.help.hover",
                                      "ui.help.keys", "ui.help.camera", "ui.help.status"};
            const char *helpBody[] = {"ui.help.pick_body", "ui.help.ground_body", "ui.help.hover_body",
                                      "ui.help.keys_body", "ui.help.camera_body", "ui.help.status_body"};
            for (std::size_t index = 0; index < std::size(helpKeys); ++index) {
                pen.text(*pen.body, strings.text(helpKeys[index]), 13.f, textX, textY, kInk, false);
                const float labelW =
                    pen.measure(*pen.body, strings.text(helpKeys[index]), fontPx(13.f, pen.scale), false) / pen.scale;
                const auto lines =
                    pen.wrap(*pen.body, strings.text(helpBody[index]), 13.f, textW - labelW - 16.f, false);
                for (std::size_t line = 0; line < lines.size(); ++line) {
                    pen.text(*pen.body, lines[line], 13.f, textX + labelW + 12.f, textY, kInk, false);
                    textY += 18.f;
                }
            }
            textY += 6.f;
            {
                const std::string hint = gradeHint(strings, battle.scenario());
                for (const std::string &line : pen.wrap(*pen.body, hint, 13.f, textW, false)) {
                    pen.text(*pen.body, line, 13.f, textX, textY, kCinnabar, false);
                    textY += 18.f;
                }
                textY += 6.f;
            }
            drawDifficultyRow(textY);
            const float goW = 120.f;
            button(cardX + (cardW - goW) * 0.5f, textY + 8.f, goW, 36.f, strings.text("ui.start"), HudAction::ToggleRun,
                   true, false, true);
            textY += 56.f;
            drawNumberRow(textY);
            for (const std::string &line : pen.wrap(*pen.body, strings.text("ui.intro_fine"), 12.f, textW, false)) {
                pen.text(*pen.body, line, 12.f, textX, textY, rgb(0x7a6346), false);
                textY += 16.f;
            }
            return textY;
        };
        if (intro) {
            // The card is as tall as its text, which depends on the language.
            pen.silent = true;
            const float cardH = drawIntro() + 14.f - cardY;
            pen.silent = false;
            cardY = std::max(cardY, 55.f + (932.f - cardH) * 0.5f);
            pen.fill(cardX, cardY, cardW, cardH, kSilk);
            pen.stroke(cardX, cardY, cardW, cardH, rgb(0xb9a57c));
            drawIntro();
        } else {
            const std::vector<std::string> followers = battle.result().end == BattleEnd::Withdrawn
                                                           ? withdrawalCompany(battle, strings)
                                                           : std::vector<std::string>{};
            const EndCard card = formatEnd(strings, battle, followers, journal_.important());
            const auto bodyLines = pen.wrap(*pen.body, card.body, 15.f, textW, false);
            const auto historyLines = pen.wrap(*pen.body, strings.text("end.history"), 12.f, textW, false);
            const std::size_t eventLines = std::max<std::size_t>(card.events.size(), 1);
            float cardH = 18.f + 20.f + 78.f + 22.f * static_cast<float>(bodyLines.size()) + 6.f + 64.f + 20.f +
                          18.f * static_cast<float>(eventLines) + 8.f + 16.f * static_cast<float>(historyLines.size()) +
                          8.f + 36.f + 16.f;
            pen.fill(cardX, cardY, cardW, cardH, kSilk);
            pen.stroke(cardX, cardY, cardW, cardH, rgb(0xb9a57c));
            float textY = cardY + 18.f;
            pen.text(*pen.body, card.eyebrow, 12.f, textX, textY, rgb(0x7a6346), false);
            const std::string level = difficultyName();
            pen.text(*pen.body,
                     (level.empty() ? level : level + " \u00b7 ") + strings.text("ui.number") + " " +
                         std::to_string(frame.battleNumber),
                     12.f, textX + textW, textY, rgb(0x7a6346), false, 1.f);
            textY += 20.f;
            pen.text(titleFont, card.grade, 64.f, textX, textY, card.victory ? kCinnabar : rgb(0x4a3d32), titleBold);
            textY += 78.f;
            for (const std::string &line : bodyLines) {
                pen.text(*pen.body, line, 15.f, textX, textY, kInk, false);
                textY += 22.f;
            }
            textY += 6.f;
            const float statW = textW / 5.f;
            for (std::size_t index = 0; index < card.stats.size(); ++index) {
                const float x = textX + statW * static_cast<float>(index);
                pen.fill(x, textY, statW - 8.f, 1.f, rgb(0xc5b18a));
                const std::string &label = card.stats[index].label;
                const float labelW = pen.measure(*pen.body, label, fontPx(11.5f, pen.scale), false) / pen.scale;
                const float labelSize = labelW > statW - 10.f ? std::max(9.f, 11.5f * (statW - 10.f) / labelW) : 11.5f;
                pen.text(*pen.body, label, labelSize, x, textY + 6.f, rgb(0x7a6346), false);
                pen.text(*pen.body, card.stats[index].value, 16.f, x, textY + 24.f, kInk, false);
            }
            textY += 64.f;
            pen.text(*pen.body, strings.text("end.events"), 12.f, textX, textY, rgb(0x7a6346), false);
            textY += 20.f;
            if (card.events.empty()) {
                pen.text(*pen.body, strings.text("end.none"), 13.f, textX, textY, kInk, false);
                textY += 18.f;
            }
            for (const std::string &line : card.events) {
                pen.text(*pen.body, line, 13.f, textX, textY, kInk, false);
                textY += 18.f;
            }
            textY += 8.f;
            for (const std::string &line : historyLines) {
                pen.text(*pen.body, line, 12.f, textX, textY, rgb(0x7a6346), false);
                textY += 16.f;
            }
            const float againW = std::max(120.f, labelWidth("end.again"));
            const float sameW = std::max(120.f, labelWidth("end.same"));
            if (frame.numberLocked) {
                button(cardX + (cardW - sameW) * 0.5f, textY + 8.f, sameW, 36.f, strings.text("end.same"),
                       HudAction::Restart, true, false, true);
            } else {
                const float left = cardX + (cardW - againW - 12.f - sameW) * 0.5f;
                button(left, textY + 8.f, againW, 36.f, strings.text("end.again"), HudAction::NewBattle, true, false,
                       true);
                button(left + againW + 12.f, textY + 8.f, sameW, 36.f, strings.text("end.same"), HudAction::Restart,
                       true, false, false);
            }
        }
    }

    if (battle.phase() > 0 && !frame.running && !ended) {
        const std::string paused = strings.text("ui.paused");
        const float width = pen.measure(*pen.body, paused, fontPx(12.f, pen.scale), false) / pen.scale + 20.f;
        const float x = 17.f + 1216.f - width - 12.f;
        pen.fill(x, 66.f, width, 22.f, rgb(0x140d0a, 180));
        pen.stroke(x, 66.f, width, 22.f, rgb(0x8e7443));
        pen.text(*pen.body, paused, 12.f, x + width * 0.5f, 69.f, kGold, false, 0.5f);
    }

    // Below the banner, so it hides neither the way out nor the general waiting there.
    if (withdrawalShown(battle, orders)) {
        const WithdrawalCard now = withdrawalCard(strings, battle);
        const float textW = pen.measure(*pen.body, now.text, fontPx(13.f, pen.scale), false) / pen.scale;
        const float gradeW = pen.measure(*pen.body, now.grade, fontPx(13.f, pen.scale), false) / pen.scale;
        const float width = textW + gradeW + 34.f;
        const float x = 17.f + (1216.f - width) * 0.5f;
        pen.fill(x, 194.f, width, 26.f, rgb(0x140d0a, 215));
        pen.stroke(x, 194.f, width, 26.f, rgb(0x8e7443));
        pen.text(*pen.body, now.text, 13.f, x + 12.f, 198.f, kPaper, false);
        pen.text(*pen.body, now.grade, 13.f, x + 22.f + textW, 198.f, gradeColor(now.kind), false);
    }

    if (journal_.banner().serial != shownBanner_) {
        shownBanner_ = journal_.banner().serial;
        bannerStart_ = frame.wallTime;
    }
    const float age = frame.wallTime - bannerStart_;
    const float alpha = journal_.banner().serial == 0 ? 0.f : bannerAlpha(age, frame.reducedMotion);
    if (alpha > 0.01f) {
        const unsigned fade = static_cast<unsigned>(std::clamp(alpha, 0.f, 1.f) * 255.f);
        const float center = 17.f + 608.f;
        pen.text(titleFont, journal_.banner().title, 48.f, center, 55.f + 932.f * 0.11f, rgb(0xcfaa5c, fade), titleBold,
                 0.5f);
        const std::string sub = journal_.banner().subtitle;
        const float subW = pen.measure(*pen.body, sub, fontPx(14.f, pen.scale), false) / pen.scale + 24.f;
        const float subY = 55.f + 932.f * 0.11f + 58.f;
        pen.fill(center - subW * 0.5f, subY, subW, 24.f, rgb(0x140d0a, static_cast<unsigned>(fade * 0.66f)));
        pen.text(*pen.body, sub, 14.f, center, subY + 3.f, rgb(0xeee3cc, fade), false, 0.5f);
    }

    if (settingsOpen_) {
        // A click outside the card closes it; a click on the card that misses every control does nothing.
        pen.fill(0.f, 0.f, 1600.f, 1000.f, rgb(0x100a08, 170));
        click(HudAction::ToggleSettings, 0.f, 0.f, 1600.f, 1000.f);
        const float cardW = 400.f;
        const float cardH = 250.f;
        const float cardX = (1600.f - cardW) * 0.5f;
        const float cardY = 260.f;
        click(HudAction::None, cardX, cardY, cardW, cardH);
        pen.fill(cardX, cardY, cardW, cardH, kLacquer2);
        pen.stroke(cardX, cardY, cardW, cardH, kGold);
        const float textX = cardX + 24.f;
        const float textW = cardW - 48.f;
        float rowY = cardY + 18.f;
        pen.text(titleFont, strings.text("ui.settings"), 22.f, textX, rowY, kGold, titleBold);
        rowY += 40.f;
        pen.text(*pen.body, strings.text("ui.language"), 12.f, textX, rowY, kMuted, false);
        rowY += 20.f;
        if (frame.languages != nullptr && !frame.languages->empty()) {
            const std::size_t count = std::min<std::size_t>(frame.languages->size(), 3);
            const float gap = 8.f;
            const float choiceW = (textW - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
            for (std::size_t index = 0; index < count; ++index) {
                const LanguageChoice &choice = (*frame.languages)[index];
                const float x = textX + (choiceW + gap) * static_cast<float>(index);
                const bool current = choice.code == frame.language;
                pen.fill(x, rowY, choiceW, 34.f, current ? kGold : kLacquer3);
                pen.stroke(x, rowY, choiceW, 34.f, current ? kGold : kRule);
                if (choice.font != nullptr) {
                    pen.text(*choice.font, choice.label, 14.f, x + choiceW * 0.5f, rowY + 8.f,
                             current ? kLacquer : kPaper, choice.bold, 0.5f);
                }
                const HudAction action = index == 0   ? HudAction::Language0
                                         : index == 1 ? HudAction::Language1
                                                      : HudAction::Language2;
                click(action, x, rowY, choiceW, 34.f);
            }
        }
        rowY += 52.f;
        pen.text(*pen.body, strings.text("ui.reduced_motion"), 13.f, textX, rowY + 6.f, kPaper, false);
        const std::string motion = strings.text(frame.reducedMotion ? "ui.on" : "ui.off");
        const float motionW =
            std::max(64.f, pen.measure(*pen.body, motion, fontPx(13.f, pen.scale), false) / pen.scale + 22.f);
        button(textX + textW - motionW, rowY, motionW, 30.f, motion, HudAction::ToggleReducedMotion, true,
               frame.reducedMotion, false);
        rowY += 52.f;
        const float closeW = std::max(
            96.f, pen.measure(*pen.body, strings.text("ui.close"), fontPx(13.f, pen.scale), false) / pen.scale + 22.f);
        button(cardX + (cardW - closeW) * 0.5f, rowY, closeW, 30.f, strings.text("ui.close"), HudAction::ToggleSettings,
               true, false, true);
    }
}

} // namespace tq
