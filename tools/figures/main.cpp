// Renders every figure, clip, frame, and view into one packed sheet and its index:
//   tq_figures <output directory>
// or a contact sheet of one clip for a look:
//   tq_figures --preview <file.png> <figure> <clip>
#include "Figures.h"
#include "Render.h"

#include <SFML/Graphics/Image.hpp>
#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

using namespace figures;

namespace {

constexpr int kSheetWidth = 4096;
constexpr int kGap = 6;

struct Shot {
    tq::Figure figure{};
    tq::Clip clip{};
    int frame = 0;
    int view = 0;
    Picture picture;
    int x = 0;
    int y = 0;
};

float headingOf(int view) { return static_cast<float>(view - 4) * kPi / 8.f; }

float momentOf(tq::Clip clip, int frame) {
    const tq::ClipInfo &info = tq::clipInfo(clip);
    return static_cast<float>(frame) / static_cast<float>(info.loop ? info.frames : std::max(1, info.frames - 1));
}

void renderAll(std::vector<Shot> &shots) {
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> workers;
    const unsigned count = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned n = 0; n < count; ++n) {
        workers.emplace_back([&] {
            for (std::size_t i = next++; i < shots.size(); i = next++) {
                Shot &shot = shots[i];
                shot.picture = render(build(shot.figure, shot.clip, momentOf(shot.clip, shot.frame)),
                                      headingOf(shot.view), tq::kFigurePixelsPerMeter * tq::kFigureScale);
            }
        });
    }
    for (std::thread &worker : workers) {
        worker.join();
    }
}

void blit(std::vector<std::uint8_t> &sheet, int width, const Shot &shot) {
    for (int y = 0; y < shot.picture.height; ++y) {
        const auto from = shot.picture.rgba.begin() + y * shot.picture.width * 4;
        std::copy(from, from + shot.picture.width * 4,
                  sheet.begin() + (static_cast<std::ptrdiff_t>(shot.y + y) * width + shot.x) * 4);
    }
}

int preview(const std::string &file, int figure, int clip) {
    std::vector<Shot> shots;
    const auto c = static_cast<tq::Clip>(clip);
    for (int view = 0; view < tq::kFigureViews; view += 2) {
        for (int frame = 0; frame < tq::clipInfo(c).frames; ++frame) {
            shots.push_back({static_cast<tq::Figure>(figure), c, frame, view, {}, 0, 0});
        }
    }
    renderAll(shots);
    constexpr int kCell = 150;
    const int width = kCell * tq::clipInfo(c).frames;
    const int height = kCell * 5;
    std::vector<std::uint8_t> sheet(static_cast<std::size_t>(width * height * 4), 0);
    for (Shot &shot : shots) {
        shot.x = shot.frame * kCell + kCell / 2 - static_cast<int>(shot.picture.anchorX);
        shot.y = shot.view / 2 * kCell + kCell * 3 / 4 - static_cast<int>(shot.picture.anchorY);
        if (shot.x < 0 || shot.y < 0 || shot.x + shot.picture.width > width || shot.y + shot.picture.height > height) {
            continue;
        }
        blit(sheet, width, shot);
    }
    const sf::Image image({static_cast<unsigned>(width), static_cast<unsigned>(height)}, sheet.data());
    return image.saveToFile(file) ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    if (argc == 5 && std::string(argv[1]) == "--preview") {
        return preview(argv[2], std::stoi(argv[3]), std::stoi(argv[4]));
    }
    if (argc != 2) {
        std::cerr << "usage: tq_figures <output directory> | --preview <file.png> <figure> <clip>\n";
        return 2;
    }
    std::vector<Shot> shots;
    for (int figure = 0; figure < tq::kFigures; ++figure) {
        for (int clip = 0; clip < tq::kClips; ++clip) {
            const auto f = static_cast<tq::Figure>(figure);
            const auto c = static_cast<tq::Clip>(clip);
            if (!tq::figureHasClip(f, c)) {
                continue;
            }
            for (int frame = 0; frame < tq::clipInfo(c).frames; ++frame) {
                for (int view = 0; view < tq::kFigureViews; ++view) {
                    shots.push_back({f, c, frame, view, {}, 0, 0});
                }
            }
        }
    }
    std::cout << shots.size() << " pictures\n";
    renderAll(shots);

    // Shelves, tallest first.
    std::vector<std::size_t> order(shots.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return shots[a].picture.height > shots[b].picture.height; });
    int x = kGap;
    int y = kGap;
    int shelf = 0;
    for (const std::size_t i : order) {
        Shot &shot = shots[i];
        if (x + shot.picture.width + kGap > kSheetWidth) {
            x = kGap;
            y += shelf + kGap;
            shelf = 0;
        }
        shot.x = x;
        shot.y = y;
        x += shot.picture.width + kGap;
        shelf = std::max(shelf, shot.picture.height);
    }
    const int height = y + shelf + kGap;
    std::vector<std::uint8_t> sheet(static_cast<std::size_t>(kSheetWidth) * static_cast<std::size_t>(height) * 4, 0);
    // Index rows in shot order: x, y, width, height, anchor x, anchor y. The game rebuilds the order from
    // FigureClips.h.
    nlohmann::json rows = nlohmann::json::array();
    for (const Shot &shot : shots) {
        blit(sheet, kSheetWidth, shot);
        rows.push_back({shot.x, shot.y, shot.picture.width, shot.picture.height,
                        static_cast<int>(std::lround(shot.picture.anchorX)),
                        static_cast<int>(std::lround(shot.picture.anchorY))});
    }
    const std::filesystem::path out = argv[1];
    const sf::Image image({static_cast<unsigned>(kSheetWidth), static_cast<unsigned>(height)}, sheet.data());
    if (!image.saveToFile(out / "figures.png")) {
        return 1;
    }
    std::ofstream index(out / "figures.json");
    index << nlohmann::json{{"schema", 1}, {"width", kSheetWidth}, {"height", height}, {"pictures", rows}}.dump()
          << '\n';
    std::cout << kSheetWidth << " x " << height << '\n';
    return index ? 0 : 1;
}
