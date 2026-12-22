#include "app/CameraControl.h"
#include "app/Keys.h"
#include "app/OpeningView.h"
#include "app/Orders.h"
#include "app/Viewport.h"
#include "core/sim/Battle.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <sstream>
#include <vector>

using namespace tq;

namespace {

constexpr float kMapW = 880.f;
constexpr float kMapH = 1100.f;

GameData loadByeok() { return loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json"); }

PointerSample mouse(PointerSample::Type type, int button, Vec2 at) {
    PointerSample sample;
    sample.type = type;
    sample.button = button;
    sample.x = at.x;
    sample.y = at.y;
    return sample;
}

PointerSample wheel(Vec2 at, float notches) {
    PointerSample sample = mouse(PointerSample::Type::Wheel, kPointerLeft, at);
    sample.wheel = notches;
    return sample;
}

} // namespace

TEST_CASE("zoom 1 places the map exactly as before") {
    const ScreenRect field = battlefieldRect();
    const MapCamera plain = mapCamera(field, kMapW, kMapH);
    Zoom panned;
    panned.focus = Vec2{100.f, 100.f};
    const MapCamera ignored = mapCamera(field, kMapW, kMapH, panned);
    CHECK(ignored.scale == plain.scale);
    CHECK(ignored.originX == plain.originX);
    CHECK(ignored.originY == plain.originY);
}

TEST_CASE("wheel zoom keeps the world point under the cursor and stays within the zoom range") {
    // Near the centre, so the zoomed view is not pushed back by the map edge.
    const Vec2 cursor{600.f, 500.f};
    const Vec2 before = worldFromLogical(cursor.x, cursor.y, kMapW, kMapH);
    const Zoom twice = zoomAround({}, 2.f, cursor.x, cursor.y, kMapW, kMapH);
    CHECK(twice.level == doctest::Approx(2.f));
    const Vec2 after = worldFromLogical(cursor.x, cursor.y, kMapW, kMapH, twice);
    CHECK(after.x == doctest::Approx(before.x).epsilon(1e-4));
    CHECK(after.y == doctest::Approx(before.y).epsilon(1e-4));

    CHECK(zoomAround(twice, 100.f, cursor.x, cursor.y, kMapW, kMapH).level == doctest::Approx(kMaxZoom));
    const Zoom out = zoomAround(twice, 0.1f, cursor.x, cursor.y, kMapW, kMapH);
    CHECK(out.level == doctest::Approx(kMinZoom));
    CHECK_FALSE(out.focus.has_value());
}

TEST_CASE("panning never shows anything beyond the map edge") {
    const ScreenRect field = battlefieldRect();
    Zoom zoom = zoomAround({}, 4.f, field.x + field.w * 0.5f, field.y + field.h * 0.5f, kMapW, kMapH);
    zoom = panBy(zoom, 100000.f, 100000.f, kMapW, kMapH);
    const Vec2 topLeft = worldFromLogical(field.x, field.y, kMapW, kMapH, zoom);
    CHECK(topLeft.x == doctest::Approx(0.f).epsilon(1e-3));
    CHECK(topLeft.y == doctest::Approx(0.f).epsilon(1e-3));
    zoom = panBy(zoom, -100000.f, -100000.f, kMapW, kMapH);
    const Vec2 bottomRight = worldFromLogical(field.x + field.w, field.y + field.h, kMapW, kMapH, zoom);
    CHECK(bottomRight.x == doctest::Approx(kMapW).epsilon(1e-3));
    CHECK(bottomRight.y == doctest::Approx(kMapH).epsilon(1e-3));
}

TEST_CASE("right click orders at zoom 1, right drag pans only when zoomed in") {
    CameraControl camera;
    const Vec2 at{625.f, 521.f};
    CHECK_FALSE(camera.handle(mouse(PointerSample::Type::Down, kPointerRight, at), kMapW, kMapH).consumed);
    CHECK_FALSE(camera.handle(mouse(PointerSample::Type::Move, kPointerLeft, {685.f, 521.f}), kMapW, kMapH).consumed);
    CHECK_FALSE(camera.handle(mouse(PointerSample::Type::Up, kPointerRight, {685.f, 521.f}), kMapW, kMapH).consumed);

    CHECK(camera.handle(wheel(at, 3.f), kMapW, kMapH).consumed);
    CHECK(camera.zoom().level > 1.9f);
    const Vec2 before = worldFromLogical(at.x, at.y, kMapW, kMapH, camera.zoom());
    CHECK_FALSE(camera.handle(mouse(PointerSample::Type::Down, kPointerRight, at), kMapW, kMapH).consumed);
    CHECK_FALSE(camera.handle(mouse(PointerSample::Type::Move, kPointerLeft, {628.f, 521.f}), kMapW, kMapH).consumed);
    const CameraControl::Result started =
        camera.handle(mouse(PointerSample::Type::Move, kPointerLeft, {665.f, 551.f}), kMapW, kMapH);
    CHECK(started.consumed);
    CHECK(started.startedPan);
    CHECK(camera.handle(mouse(PointerSample::Type::Up, kPointerRight, {665.f, 551.f}), kMapW, kMapH).consumed);
    // The ground under the press follows the pointer.
    const Vec2 grabbed = worldFromLogical(665.f, 551.f, kMapW, kMapH, camera.zoom());
    CHECK(grabbed.x == doctest::Approx(before.x).epsilon(1e-3));
    CHECK(grabbed.y == doctest::Approx(before.y).epsilon(1e-3));

    CHECK(camera.handle(mouse(PointerSample::Type::Down, kPointerMiddle, at), kMapW, kMapH).consumed);
    CHECK(camera.handle(mouse(PointerSample::Type::Move, kPointerLeft, {605.f, 501.f}), kMapW, kMapH).consumed);
    CHECK(camera.handle(mouse(PointerSample::Type::Up, kPointerMiddle, {605.f, 501.f}), kMapW, kMapH).consumed);

    camera.reset();
    CHECK(camera.zoom().level == doctest::Approx(1.f));
    CHECK_FALSE(camera.zoom().focus.has_value());
}

TEST_CASE("selection and orders stay accurate when zoomed in") {
    const GameData data = loadByeok();
    BattleOptions options;
    options.aiEnabled = false;
    Battle battle(data.defs, data.scenario, 1, options);
    battle.step();
    const UnitId left = *battle.sceneUnit("jiading_left");
    const UnitId enemy = *battle.sceneUnit("van_teppo_right");
    const Zoom zoom = zoomAround({}, 3.f, 600.f, 400.f, kMapW, kMapH);

    OrderState state;
    const Vec2 unitAt = logicalFromWorld(battle.unit(left).pos.x, battle.unit(left).pos.y, kMapW, kMapH, zoom);
    applyPointer(state, battle, mouse(PointerSample::Type::Down, kPointerLeft, unitAt), kMapW, kMapH, 0.f, zoom);
    applyPointer(state, battle, mouse(PointerSample::Type::Up, kPointerLeft, unitAt), kMapW, kMapH, 0.f, zoom);
    REQUIRE(state.selected == std::vector<UnitId>{left});

    const Vec2 ground = logicalFromWorld(420.f, 300.f, kMapW, kMapH, zoom);
    applyPointer(state, battle, mouse(PointerSample::Type::Down, kPointerLeft, ground), kMapW, kMapH, 0.f, zoom);
    const std::vector<Command> moved =
        applyPointer(state, battle, mouse(PointerSample::Type::Up, kPointerLeft, ground), kMapW, kMapH, 0.f, zoom);
    REQUIRE(moved.size() == 1);
    CHECK(moved[0].point.x == doctest::Approx(420.f).epsilon(1e-3));
    CHECK(moved[0].point.y == doctest::Approx(300.f).epsilon(1e-3));

    const Zoom far = zoomAround({}, 2.f, 600.f, 800.f, kMapW, kMapH);
    const Vec2 foe = logicalFromWorld(battle.unit(enemy).pos.x, battle.unit(enemy).pos.y, kMapW, kMapH, far);
    applyPointer(state, battle, mouse(PointerSample::Type::Down, kPointerRight, foe), kMapW, kMapH, 0.f, far);
    const std::vector<Command> attacked =
        applyPointer(state, battle, mouse(PointerSample::Type::Up, kPointerRight, foe), kMapW, kMapH, 0.f, far);
    REQUIRE(attacked.size() == 1);
    CHECK(attacked[0].type == Command::Type::Attack);
    CHECK(attacked[0].target == enemy);
}

TEST_CASE("scripts can wheel and pan") {
    std::istringstream in("0 wheel 500 400 2\n0.5 mdrag 500 400 450 350\n1 rdrag 500 400 520 420\n");
    const std::vector<ScriptEvent> events = parseScript(in);
    REQUIRE(events.size() == 3);
    for (const ScriptEvent &event : events) {
        CHECK(isPointerAction(event.action));
    }
    const std::vector<PointerSample> wheeled = samplesForScript(events[0]);
    REQUIRE(wheeled.size() == 2);
    CHECK(wheeled[1].type == PointerSample::Type::Wheel);
    CHECK(wheeled[1].wheel == doctest::Approx(2.f));
    const std::vector<PointerSample> panned = samplesForScript(events[1]);
    REQUIRE(panned.size() >= 4);
    CHECK(panned[1].type == PointerSample::Type::Down);
    CHECK(panned[1].button == kPointerMiddle);
    CHECK(panned.back().type == PointerSample::Type::Up);
    CHECK(samplesForScript(events[2])[1].button == kPointerRight);
}

TEST_CASE("the near view starts at 2x and still picks units") {
    CHECK_FALSE(nearView(zoomAround({}, 1.9f, 625.f, 521.f, kMapW, kMapH)));
    CHECK(nearView(zoomAround({}, 2.f, 625.f, 521.f, kMapW, kMapH)));

    const GameData data = loadByeok();
    BattleOptions options;
    options.aiEnabled = false;
    Battle battle(data.defs, data.scenario, 1, options);
    battle.step();
    const UnitId li = *battle.sceneUnit("li_rusong");
    const Zoom zoom = zoomAround({}, 3.f, 625.f, 300.f, kMapW, kMapH);
    const float scale = mapCamera(battlefieldRect(), kMapW, kMapH, zoom).scale;
    const Vec2 at = battle.unit(li).pos;
    CHECK(pickUnit(battle, at.x, at.y, scale, 0.f, kNearChitScale) == li);

    OrderState state;
    const Vec2 click = logicalFromWorld(at.x, at.y, kMapW, kMapH, zoom);
    applyPointer(state, battle, mouse(PointerSample::Type::Down, kPointerLeft, click), kMapW, kMapH, 0.f, zoom);
    applyPointer(state, battle, mouse(PointerSample::Type::Up, kPointerLeft, click), kMapW, kMapH, 0.f, zoom);
    CHECK(state.selected == std::vector<UnitId>{li});
}

namespace {

Zoom centred(float level) {
    const ScreenRect field = battlefieldRect();
    return zoomAround({}, level, field.x + field.w * 0.5f, field.y + field.h * 0.5f, kMapW, kMapH);
}

sf::Event keyDown(sf::Keyboard::Key key) {
    sf::Event::KeyPressed pressed;
    pressed.code = key;
    return sf::Event(pressed);
}

sf::Event keyUp(sf::Keyboard::Key key) {
    sf::Event::KeyReleased released;
    released.code = key;
    return sf::Event(released);
}

PanKeys rightKey() {
    PanKeys keys;
    keys.right = true;
    return keys;
}

} // namespace

TEST_CASE("a key pan moves the same screen distance at every zoom") {
    const float seconds = 0.1f;
    const float expected = kKeyPanSpeedPx * seconds;
    for (const float level : {2.f, 2.2f, 3.f, 4.f}) {
        CAPTURE(level);
        const Zoom before = centred(level);
        const Zoom after = keyPan(before, rightKey(), seconds, kMapW, kMapH);
        // A world point at the centre slides left by the pan distance: the view moved right.
        const Vec2 world{kMapW * 0.5f, kMapH * 0.5f};
        const Vec2 was = logicalFromWorld(world.x, world.y, kMapW, kMapH, before);
        const Vec2 now = logicalFromWorld(world.x, world.y, kMapW, kMapH, after);
        CHECK(was.x - now.x == doctest::Approx(expected).epsilon(1e-3));
        CHECK(now.y == doctest::Approx(was.y).epsilon(1e-4));
    }
    // At 1x the map already fills the view, so keys do nothing.
    const Zoom whole = keyPan({}, rightKey(), seconds, kMapW, kMapH);
    CHECK(whole.level == doctest::Approx(kMinZoom));
    CHECK_FALSE(whole.focus.has_value());
}

TEST_CASE("key pan speed: Shift doubles it and diagonals are normalised") {
    PanKeys keys = rightKey();
    CHECK(keyPanStep(keys, 1.f).x == doctest::Approx(kKeyPanSpeedPx));
    keys.fast = true;
    CHECK(keyPanStep(keys, 1.f).x == doctest::Approx(kKeyPanSpeedPx * kKeyPanFastFactor));
    PanKeys diagonal;
    diagonal.up = true;
    diagonal.left = true;
    const Vec2 step = keyPanStep(diagonal, 1.f);
    CHECK(std::hypot(step.x, step.y) == doctest::Approx(kKeyPanSpeedPx));
    CHECK(step.x < 0.f);
    CHECK(step.y < 0.f);
    PanKeys opposite;
    opposite.left = true;
    opposite.right = true;
    CHECK(keyPanStep(opposite, 1.f).x == 0.f);
}

TEST_CASE("the same total time pans the same distance under any frame pacing") {
    PanKeys keys;
    keys.right = true;
    keys.down = true;
    const auto run = [&](const std::vector<float> &frames, float level) {
        Zoom zoom = centred(level);
        for (const float frame : frames) {
            zoom = keyPan(zoom, keys, frame, kMapW, kMapH);
        }
        REQUIRE(zoom.focus.has_value());
        return *zoom.focus;
    };
    // 0.5 s in total; at 3x that stays clear of the map edge, at 2x the view reaches the edge and stops there.
    const std::vector<float> once{0.5f};
    const std::vector<float> steady(30, 0.5f / 30.f);
    const std::vector<float> uneven{0.004f, 0.25f, 0.016f, 0.03f, 0.1f, 0.033f, 0.067f};
    for (const float level : {2.f, 3.f}) {
        CAPTURE(level);
        const Vec2 a = run(once, level);
        const Vec2 b = run(steady, level);
        const Vec2 c = run(uneven, level);
        CHECK(b.x == doctest::Approx(a.x).epsilon(1e-4));
        CHECK(b.y == doctest::Approx(a.y).epsilon(1e-4));
        CHECK(c.x == doctest::Approx(a.x).epsilon(1e-4));
        CHECK(c.y == doctest::Approx(a.y).epsilon(1e-4));
    }
}

TEST_CASE("held keys come from events and losing focus clears them") {
    HeldKeys held;
    held.apply(keyDown(sf::Keyboard::Key::W));
    held.apply(keyDown(sf::Keyboard::Key::LShift));
    CHECK(panKeys(held).up);
    CHECK(panKeys(held).fast);
    held.apply(keyUp(sf::Keyboard::Key::LShift));
    CHECK_FALSE(panKeys(held).fast);
    held.apply(keyDown(sf::Keyboard::Key::Right));
    CHECK(panKeys(held).right);
    held.apply(sf::Event(sf::Event::FocusLost{}));
    CHECK(held.empty());
    const PanKeys none = panKeys(held);
    CHECK_FALSE(none.up);
    CHECK_FALSE(none.right);
    CHECK(keyPanStep(none, 1.f).x == 0.f);
}

TEST_CASE("Ctrl+A selects all; A alone only pans") {
    CHECK_FALSE(orderKeyFromKeyboard({sf::Keyboard::Key::A, false}).has_value());
    REQUIRE(orderKeyFromKeyboard({sf::Keyboard::Key::A, true}).has_value());
    CHECK(*orderKeyFromKeyboard({sf::Keyboard::Key::A, true}) == OrderKey::All);
    CHECK(*orderKeyFromKeyboard({sf::Keyboard::Key::H, false}) == OrderKey::Hold);

    HeldKeys held;
    held.press(sf::Keyboard::Key::A);
    CHECK(panKeys(held).left);
    // Holding Ctrl for Ctrl+A does not nudge the view.
    held.press(sf::Keyboard::Key::LControl);
    CHECK_FALSE(panKeys(held).left);
}

TEST_CASE("the opening view shows the whole Ming army in the near view") {
    GameData data = loadByeok();
    const float mapW = data.scenario.map.width;
    const float mapH = data.scenario.map.height;
    const ScreenRect field = battlefieldRect();
    const auto onScreen = [&](const Zoom &zoom, Vec2 world) {
        // Half a pixel of slack: a fitted box touches the screen edge exactly.
        const Vec2 at = logicalFromWorld(world.x, world.y, mapW, mapH, zoom);
        const float slack = 0.5f;
        return at.x >= field.x - slack && at.x <= field.x + field.w + slack && at.y >= field.y - slack &&
               at.y <= field.y + field.h + slack;
    };

    // byeokjegwan sets opening_view: zoom 2.2 at (440, 475).
    const Zoom set = openingZoom(data);
    CHECK(set.level == doctest::Approx(2.2f));
    REQUIRE(set.focus.has_value());
    CHECK(set.focus->x == doctest::Approx(440.f));
    CHECK(set.focus->y == doctest::Approx(475.f));
    CHECK(nearBlend(set) == doctest::Approx(1.f));
    CHECK(startZoom(data, StartView::Overview).level == doctest::Approx(kMinZoom));
    CHECK_FALSE(startZoom(data, StartView::Overview).focus.has_value());

    // Without it the view fits every player unit, never below 2.2x.
    data.openingView.reset();
    const Zoom fitted = openingZoom(data);
    CHECK(fitted.level >= kOpeningMinZoom);
    CHECK(fitted.level <= kMaxZoom);
    for (const Zoom &zoom : {set, fitted}) {
        for (const Placement &unit : data.scenario.deployment) {
            if (data.defs.types[unit.type].side == Side::Ming) {
                CAPTURE(unit.id);
                CHECK(onScreen(zoom, unit.pos));
            }
        }
    }
    const WorldBox box = playerBox(data);
    CHECK(onScreen(fitted, box.min));
    CHECK(onScreen(fitted, box.max));
}

TEST_CASE("an opening that cannot fit the player's units uses 2.2x on their centre") {
    WorldBox wide;
    wide.add({100.f, 500.f}, 10.f);
    wide.add({780.f, 520.f}, 10.f);
    const Zoom zoom = fitOpening(wide, kMapW, kMapH);
    CHECK(zoom.level == doctest::Approx(kOpeningMinZoom));
    REQUIRE(zoom.focus.has_value());
    CHECK(zoom.focus->x == doctest::Approx(440.f));
    CHECK(zoom.focus->y == doctest::Approx(510.f));

    WorldBox small;
    small.add({440.f, 500.f}, 20.f);
    CHECK(fitOpening(small, kMapW, kMapH).level == doctest::Approx(kMaxZoom));
}

TEST_CASE("keys masked by an IME are read from their scancodes") {
    // Microsoft Pinyin reports letter keys as VK_PROCESSKEY, which SFML turns into Key::Unknown.
    using Key = sf::Keyboard::Key;
    using Scan = sf::Keyboard::Scan;
    CHECK(keyFromEvent(Key::Unknown, Scan::W) == Key::W);
    CHECK(keyFromEvent(Key::Unknown, Scan::A) == Key::A);
    CHECK(keyFromEvent(Key::Unknown, Scan::Z) == Key::Z);
    CHECK(keyFromEvent(Key::Unknown, Scan::Num1) == Key::Num1);
    CHECK(keyFromEvent(Key::Unknown, Scan::Num9) == Key::Num9);
    CHECK(keyFromEvent(Key::Unknown, Scan::Num0) == Key::Num0);
    CHECK(keyFromEvent(Key::Unknown, Scan::Space) == Key::Space);
    CHECK(keyFromEvent(Key::Unknown, Scan::Up) == Key::Up);
    CHECK(keyFromEvent(Key::Unknown, Scan::LShift) == Key::LShift);
    CHECK(keyFromEvent(Key::Unknown, Scan::F12) == Key::Unknown);
    // A key the layout already named is kept, so other layouts keep their own letters.
    CHECK(keyFromEvent(Key::Q, Scan::A) == Key::Q);

    HeldKeys held;
    sf::Event::KeyPressed masked;
    masked.code = Key::Unknown;
    masked.scancode = Scan::D;
    held.apply(sf::Event(masked));
    CHECK(panKeys(held).right);
    sf::Event::KeyReleased up;
    up.code = Key::D;
    up.scancode = Scan::D;
    held.apply(sf::Event(up));
    CHECK_FALSE(panKeys(held).right);
}

TEST_CASE("a key press keeps the Ctrl state it arrived with") {
    // On a slow frame, Ctrl down, A, and Ctrl up all arrive before the frame handles any key.
    using Key = sf::Keyboard::Key;
    HeldKeys held;
    held.press(Key::LControl);
    held.press(Key::A);
    const KeyPress withCtrl = keyPress(Key::A, held);
    held.release(Key::A);
    held.release(Key::LControl);
    CHECK(orderKeyFromKeyboard(withCtrl) == OrderKey::All);

    // The other way round: A alone, then Ctrl in the same frame, is not a select-all.
    held.press(Key::A);
    const KeyPress alone = keyPress(Key::A, held);
    held.press(Key::LControl);
    CHECK_FALSE(orderKeyFromKeyboard(alone).has_value());
}
