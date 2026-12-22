"""Shrinks the sheet from tq_figures to a 256-colour PNG for the repository (needs Pillow).

    python tools/figures/pack.py <figures.png from tq_figures> assets/textures/soldiers/figures.png
"""

import sys

from PIL import Image


def main():
    Image.MAX_IMAGE_PIXELS = None
    sheet = Image.open(sys.argv[1]).convert("RGBA")
    packed = sheet.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    packed.save(sys.argv[2])


if __name__ == "__main__":
    main()
