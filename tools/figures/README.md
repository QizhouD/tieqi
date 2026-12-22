# Figure sheet renderer

`tq_figures` draws every soldier, horse, and general of the near view from code: signed-distance solids posed by
`Figures.cpp`, ray-marched, shaded, and outlined by `Render.cpp`. Clips and views are listed in `src/app/FigureClips.h`, which
the game shares.

```
cmake --build --preset ci --target tq_figures
build/ci/tq_figures build/figures                            # figures.png and figures.json, about 3 minutes on 4 cores
python3 tools/figures/pack.py build/figures/figures.png assets/textures/soldiers/figures.png   # 256 colours, needs Pillow
cp build/figures/figures.json assets/textures/soldiers/
build/ci/tq_figures --preview out.png <figure> <clip>        # one clip, all drawn headings
```

Register a new sheet in `assets/AI_ASSETS.md`. `tests/app/figures.cpp` checks the sheet against the clip tables.
