// B1: a map larger than the first battlefield keeps the size of a soldier at each zoom level, zooms out until it fits,
// is painted in tiles, and has an overview in the corner.
#include "app/CameraControl.h"
#include "app/MapTiles.h"
#include "app/Minimap.h"
#include "app/OpeningView.h"
#include "app/Viewport.h"

#include <doctest/doctest.h>

using namespace tq;

namespace {

constexpr float kW = 2400.f;
constexpr float kH = 3600.f;

PointerSample at(PointerSample::Type type, float x, float y, int button = kPointerLeft) {
    PointerSample sample;
    sample.type = type;
    sample.button = button;
    sample.x = x;
    sample.y = y;
    return sample;
}

} // namespace

TEST_CASE("a zoom level shows the same metres on every map") {
    const ScreenRect field = battlefieldRect();
    for (const float level : {1.f, 2.2f, 6.f, 12.f}) {
        const MapCamera small = mapCamera(field, 880.f, 1100.f, zoomAt(level, {440.f, 500.f}, 880.f, 1100.f));
        const MapCamera large = mapCamera(field, kW, kH, zoomAt(level, {1200.f, 1800.f}, kW, kH));
        CHECK(large.scale == doctest::Approx(small.scale));
    }
}

TEST_CASE("the default view and the farthest zoom show the whole large map") {
    const ScreenRect field = battlefieldRect();
    CHECK(minZoom(880.f, 1100.f) == 1.f);
    CHECK(minZoom(kW, kH) < 0.4f);
    const MapCamera whole = mapCamera(field, kW, kH);
    CHECK(whole.originX >= field.x);
    CHECK(whole.originY >= field.y);
    CHECK(whole.originY + kH * whole.scale <= field.y + field.h);

    Zoom zoom = zoomAt(2.2f, {1200.f, 900.f}, kW, kH);
    for (int i = 0; i < 20; ++i) {
        zoom = zoomAround(zoom, 1.f / kWheelZoomStep, 600.f, 500.f, kW, kH);
    }
    CHECK(wholeMap(zoom, kW, kH));
    CHECK(mapCamera(field, kW, kH, zoom).scale == doctest::Approx(whole.scale));
    // One notch in from there is a small step, not a jump to level 1.
    const Zoom in = zoomAround(Zoom{}, kWheelZoomStep, 600.f, 500.f, kW, kH);
    CHECK(in.level == doctest::Approx(minZoom(kW, kH) * kWheelZoomStep));
    CHECK_FALSE(wholeMap(in, kW, kH));
}

TEST_CASE("between the whole map and level 1 the view pans") {
    const Zoom zoom = zoomAt(0.7f, {1200.f, 1800.f}, kW, kH);
    const Zoom moved = panBy(zoom, 0.f, -100.f, kW, kH);
    REQUIRE(moved.focus.has_value());
    CHECK(moved.focus->y > zoom.focus->y);
}

TEST_CASE("large maps are painted in tiles that cover them without overlap") {
    const std::vector<Aabb> one = mapTiles(880.f, 1100.f, mapPixelsPerMeter(880.f, 1100.f));
    REQUIRE(one.size() == 1);
    CHECK(mapPixelsPerMeter(880.f, 1100.f) == kMapPixelsPerMeter);

    const float ppm = mapPixelsPerMeter(kW, kH);
    float area = 0.f;
    for (const Aabb &tile : mapTiles(kW, kH, ppm)) {
        CHECK(tile.w * ppm <= kMapTilePixels);
        CHECK(tile.h * ppm <= kMapTilePixels);
        CHECK(tile.x + tile.w <= kW + 0.01f);
        CHECK(tile.y + tile.h <= kH + 0.01f);
        area += tile.w * tile.h;
    }
    CHECK(area == doctest::Approx(kW * kH));
}

TEST_CASE("the overview moves the view and hides when it would tell nothing new") {
    CHECK_FALSE(minimapShown(zoomAt(3.f, {440.f, 500.f}, 880.f, 1100.f), 880.f, 1100.f));
    CHECK_FALSE(minimapShown({}, kW, kH));
    Zoom zoom = zoomAt(3.f, {1200.f, 1800.f}, kW, kH);
    REQUIRE(minimapShown(zoom, kW, kH));

    const ScreenRect box = minimapRect(kW, kH);
    const ScreenRect field = battlefieldRect();
    CHECK(box.x >= field.x);
    CHECK(box.y + box.h <= field.y + field.h);

    Minimap minimap;
    CHECK_FALSE(minimap.handle(at(PointerSample::Type::Down, box.x + box.w + 30.f, box.y), zoom, kW, kH));
    CHECK_FALSE(minimap.handle(at(PointerSample::Type::Move, box.x + 5.f, box.y + 5.f), zoom, kW, kH));
    CHECK(minimap.handle(at(PointerSample::Type::Down, box.x + box.w * 0.5f, box.y + box.h * 0.25f), zoom, kW, kH));
    CHECK(zoom.level == doctest::Approx(3.f));
    CHECK(zoom.focus->y == doctest::Approx(kH * 0.25f));
    // Dragging past the edge stops at the edge of the map.
    CHECK(minimap.handle(at(PointerSample::Type::Move, box.x + box.w * 0.5f, box.y - 400.f), zoom, kW, kH));
    CHECK(worldFromLogical(field.x, field.y, kW, kH, zoom).y == doctest::Approx(0.f).epsilon(0.01));
    CHECK(minimap.handle(at(PointerSample::Type::Up, box.x, box.y), zoom, kW, kH));
    CHECK_FALSE(minimap.handle(at(PointerSample::Type::Move, box.x, box.y), zoom, kW, kH));
    // A right click on it does not order anyone to the ground beneath.
    const Zoom before = zoom;
    CHECK(minimap.handle(at(PointerSample::Type::Down, box.x + 5.f, box.y + 5.f, kPointerRight), zoom, kW, kH));
    CHECK(zoom.focus->x == before.focus->x);
}
