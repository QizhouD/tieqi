#include "app/FigureSheet.h"

#include <SFML/Graphics/Image.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numbers>

namespace tq {
namespace {

// First picture of each figure and clip; -1 where there is none. The last entry is the total.
struct Starts {
    std::array<int, static_cast<std::size_t>(kFigures *kClips)> at{};
    int total = 0;
};

Starts countStarts() {
    Starts starts;
    for (int figure = 0; figure < kFigures; ++figure) {
        for (int clip = 0; clip < kClips; ++clip) {
            const auto slot = static_cast<std::size_t>(figure * kClips + clip);
            if (!figureHasClip(static_cast<Figure>(figure), static_cast<Clip>(clip))) {
                starts.at[slot] = -1;
                continue;
            }
            starts.at[slot] = starts.total;
            starts.total += clipInfo(static_cast<Clip>(clip)).frames * kFigureViews;
        }
    }
    return starts;
}

const Starts &starts() {
    static const Starts value = countStarts();
    return value;
}

} // namespace

std::size_t figurePictureCount() { return static_cast<std::size_t>(starts().total); }

int figurePictureIndex(Figure figure, Clip clip, int frame, int view) {
    const int first = starts().at[static_cast<std::size_t>(static_cast<int>(figure) * kClips + static_cast<int>(clip))];
    if (first < 0) {
        return -1;
    }
    const int frames = clipInfo(clip).frames;
    return first + std::clamp(frame, 0, frames - 1) * kFigureViews + std::clamp(view, 0, kFigureViews - 1);
}

int figureFrame(Clip clip, float moment) {
    const ClipInfo &info = clipInfo(clip);
    const float at = std::clamp(moment, 0.f, 1.f) * static_cast<float>(info.loop ? info.frames : info.frames - 1);
    const int frame = info.loop ? static_cast<int>(at) : static_cast<int>(std::lround(at));
    return std::clamp(frame, 0, info.frames - 1);
}

int figureHeading(float facing) {
    const int step = static_cast<int>(std::lround(facing / (std::numbers::pi_v<float> * 0.125f)));
    return ((step % kFigureHeadings) + kFigureHeadings) % kFigureHeadings;
}

std::vector<FigurePicture> loadFigureIndex(const std::filesystem::path &file, sf::Vector2u &sheetSize) {
    std::ifstream in(file);
    if (!in) {
        return {};
    }
    const nlohmann::json root = nlohmann::json::parse(in, nullptr, false);
    if (root.is_discarded() || !root.is_object() || root.value("schema", 0) != 1 || !root.contains("pictures") ||
        !root["pictures"].is_array() || root["pictures"].size() != figurePictureCount()) {
        return {};
    }
    sheetSize = {root.value("width", 0u), root.value("height", 0u)};
    std::vector<FigurePicture> pictures;
    pictures.reserve(root["pictures"].size());
    for (const nlohmann::json &row : root["pictures"]) {
        if (!row.is_array() || row.size() != 6 ||
            !std::all_of(row.begin(), row.end(), [](const nlohmann::json &v) { return v.is_number_integer(); })) {
            return {};
        }
        FigurePicture picture;
        picture.rect = {{row[0].get<int>(), row[1].get<int>()}, {row[2].get<int>(), row[3].get<int>()}};
        picture.anchor = {static_cast<float>(row[4].get<int>()), static_cast<float>(row[5].get<int>())};
        const sf::Vector2i end = picture.rect.position + picture.rect.size;
        if (picture.rect.position.x < 0 || picture.rect.position.y < 0 || picture.rect.size.x <= 0 ||
            picture.rect.size.y <= 0 || end.x > static_cast<int>(sheetSize.x) ||
            end.y > static_cast<int>(sheetSize.y)) {
            return {};
        }
        pictures.push_back(picture);
    }
    return pictures;
}

bool FigureSheet::load(const std::filesystem::path &assetRoot) {
    ready_ = false;
    const std::filesystem::path folder = assetRoot / "textures" / "soldiers";
    sf::Vector2u size{};
    pictures_ = loadFigureIndex(folder / "figures.json", size);
    if (pictures_.empty()) {
        std::cerr << "soldier figures: " << (folder / "figures.json").string() << " is missing or does not match\n";
        return false;
    }
    sf::Image image;
    if (!image.loadFromFile(folder / "figures.png") || image.getSize() != size) {
        std::cerr << "soldier figures: " << (folder / "figures.png").string() << " is missing or has the wrong size\n";
        return false;
    }
    if (std::max(size.x, size.y) > sf::Texture::getMaximumSize()) {
        std::cerr << "soldier figures: the sheet is larger than this graphics card allows\n";
        return false;
    }
    std::vector<std::uint8_t> pixels(image.getPixelsPtr(),
                                     image.getPixelsPtr() + static_cast<std::size_t>(size.x) * size.y * 4u);
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        const unsigned a = pixels[i + 3];
        if (a == 255) {
            continue;
        }
        for (std::size_t c = 0; c < 3; ++c) {
            pixels[i + c] = static_cast<std::uint8_t>((pixels[i + c] * a + 127u) / 255u);
        }
    }
    if (!texture_.resize(size)) {
        std::cerr << "soldier figures: no room for the sheet on the graphics card\n";
        return false;
    }
    texture_.update(pixels.data());
    texture_.setSmooth(true);
    if (!texture_.generateMipmap()) {
        std::cerr << "soldier figures: no mipmaps, distant soldiers may shimmer\n";
    }
    ready_ = true;
    return true;
}

const FigurePicture &FigureSheet::picture(Figure figure, Clip clip, int frame, int view) const {
    int index = figurePictureIndex(figure, clip, frame, view);
    if (index < 0) {
        index = figurePictureIndex(figure, figureHasClip(figure, Clip::Idle) ? Clip::Idle : Clip::FallBack, 0, view);
    }
    return pictures_[static_cast<std::size_t>(index)];
}

} // namespace tq
