#pragma once

#include "app/FigureClips.h"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>

#include <filesystem>
#include <vector>

namespace tq {

// Where one view of one frame lies on the sheet; the anchor is the ground point under the figure.
struct FigurePicture {
    sf::IntRect rect;
    sf::Vector2f anchor;
};

// Pictures in the sheet, in the order tq_figures writes them: figure, clip, frame, view.
std::size_t figurePictureCount();

// The index of a picture, or npos-like -1 when the figure has no such clip.
int figurePictureIndex(Figure figure, Clip clip, int frame, int view);

// The frame of a clip at a moment from 0 to 1.
int figureFrame(Clip clip, float moment);

// The nearest of the sixteen headings for a world facing.
int figureHeading(float facing);

// Reads the index next to the sheet. Empty when it is missing or does not fit FigureClips.h.
std::vector<FigurePicture> loadFigureIndex(const std::filesystem::path &file, sf::Vector2u &sheetSize);

// The packed soldier sheet (V15): assets/textures/soldiers/figures.png and figures.json, rendered by tq_figures.
// The texture holds premultiplied colour, smoothed and mipmapped.
class FigureSheet {
  public:
    // False, with a warning, when the files are missing or do not match; the game then falls back to the old atlas.
    bool load(const std::filesystem::path &assetRoot);
    bool ready() const { return ready_; }
    const sf::Texture &texture() const { return texture_; }
    const FigurePicture &picture(Figure figure, Clip clip, int frame, int view) const;

  private:
    sf::Texture texture_;
    std::vector<FigurePicture> pictures_;
    bool ready_ = false;
};

} // namespace tq
