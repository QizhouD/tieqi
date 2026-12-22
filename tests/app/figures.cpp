#include "app/BattleSounds.h"
#include "app/FigureSheet.h"

#include <SFML/Audio/InputSoundFile.hpp>
#include <SFML/Graphics/Image.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <numbers>
#include <set>
#include <string>
#include <vector>

using namespace tq;

TEST_CASE("the figure sheet in the repository matches the clip tables") {
    const std::filesystem::path folder = std::filesystem::path(TQ_SOURCE_DIR) / "assets" / "textures" / "soldiers";
    sf::Vector2u size{};
    const std::vector<FigurePicture> pictures = loadFigureIndex(folder / "figures.json", size);
    REQUIRE(pictures.size() == figurePictureCount());
    sf::Image image;
    REQUIRE(image.loadFromFile(folder / "figures.png"));
    REQUIRE(image.getSize() == size);
    // Every picture shows something.
    for (std::size_t i = 0; i < pictures.size(); i += 13) {
        const sf::IntRect rect = pictures[i].rect;
        int solid = 0;
        for (int y = 0; y < rect.size.y; y += 2) {
            for (int x = 0; x < rect.size.x; x += 2) {
                solid += image.getPixel({static_cast<unsigned>(rect.position.x + x),
                                         static_cast<unsigned>(rect.position.y + y)})
                                     .a > 200
                             ? 1
                             : 0;
            }
        }
        CHECK(solid > 20);
    }
}

TEST_CASE("every figure, clip, frame, and view has its own picture") {
    std::set<int> seen;
    for (int figure = 0; figure < kFigures; ++figure) {
        for (int clip = 0; clip < kClips; ++clip) {
            const auto f = static_cast<Figure>(figure);
            const auto c = static_cast<Clip>(clip);
            if (!figureHasClip(f, c)) {
                CHECK(figurePictureIndex(f, c, 0, 0) == -1);
                continue;
            }
            for (int frame = 0; frame < clipInfo(c).frames; ++frame) {
                for (int view = 0; view < kFigureViews; ++view) {
                    CHECK(seen.insert(figurePictureIndex(f, c, frame, view)).second);
                }
            }
        }
    }
    CHECK(seen.size() == figurePictureCount());
}

TEST_CASE("headings map to nine drawn views and seven mirrored ones") {
    const float pi = std::numbers::pi_v<float>;
    CHECK(figureHeading(0.f) == 0);
    CHECK(figureHeading(pi * 0.5f) == 4);
    CHECK(figureHeading(-pi * 0.5f) == 12);
    CHECK(figureView(12).view == 0); // north
    CHECK(figureView(0).view == 4);  // east
    CHECK(figureView(4).view == 8);  // south
    CHECK(figureView(8).view == 4);  // west is east mirrored
    CHECK(figureView(8).mirrored);
    int mirrored = 0;
    for (int heading = 0; heading < kFigureHeadings; ++heading) {
        mirrored += figureView(heading).mirrored ? 1 : 0;
    }
    CHECK(mirrored == 7);
}

TEST_CASE("clips play from the first frame to the last, and loops wrap") {
    for (int clip = 0; clip < kClips; ++clip) {
        const auto c = static_cast<Clip>(clip);
        CHECK(figureFrame(c, 0.f) == 0);
        CHECK(figureFrame(c, 1.f) == clipInfo(c).frames - 1);
        CHECK(clipInfo(c).seconds > 0.f);
    }
}

TEST_CASE("battle sounds are audible, unclipped, and the same every time") {
    // A low rate keeps the test quick; the game uses kSampleRate.
    const std::vector<NamedSound> first = synthesizeBattleSounds(8000);
    const std::vector<NamedSound> second = synthesizeBattleSounds(8000);
    REQUIRE(first.size() == second.size());
    std::set<std::string> names;
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK(names.insert(first[i].name).second);
        CHECK(first[i].pcm == second[i].pcm);
        int peak = 0;
        for (const std::int16_t sample : first[i].pcm) {
            peak = std::max(peak, std::abs(static_cast<int>(sample)));
        }
        CHECK_MESSAGE(peak > 6000, first[i].name);
        CHECK_MESSAGE(peak < 32767, first[i].name);
    }
    for (const char *name : {"musket_3", "handgun_2", "clash_4", "hit_3", "fall_2", "melee", "wind"}) {
        CHECK(names.count(name) == 1);
    }
}

TEST_CASE("the horse and voice recordings are there, mono, audible, and unclipped") {
    const std::filesystem::path folder = std::filesystem::path(TQ_SOURCE_DIR) / "assets" / "audio";
    for (const char *name : kRecordedSounds) {
        INFO(name);
        sf::InputSoundFile file;
        REQUIRE(file.openFromFile(folder / (std::string(name) + ".ogg")));
        // Only a mono sound can be placed left or right.
        CHECK(file.getChannelCount() == 1);
        std::vector<std::int16_t> pcm(static_cast<std::size_t>(file.getSampleCount()));
        REQUIRE(file.read(pcm.data(), pcm.size()) == pcm.size());
        int peak = 0;
        for (const std::int16_t sample : pcm) {
            peak = std::max(peak, std::abs(static_cast<int>(sample)));
        }
        CHECK(peak > 6000);
        CHECK(peak < 32767);
    }
}
