# Recorded sounds

The horses and voices of the battle are recordings from [Freesound](https://freesound.org). Every source is published under
[Creative Commons 0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (public domain dedication): it may be changed
and distributed, for any purpose, without permission or credit. Licences checked on each page on 2026-12-22. The authors are
credited here anyway, with thanks.

| Files | Source | Author |
|---|---|---|
| `neigh_1.ogg`, `neigh_2.ogg` | [horse's whinny](https://freesound.org/people/Kubuzz/sounds/347036/) | Kubuzz |
| `hooves.ogg` | [6 horses gallop.wav](https://freesound.org/people/bruno.auzet/sounds/527430/) | bruno.auzet |
| `cry_1.ogg` to `cry_3.ogg` | [Man screaming.wav](https://freesound.org/people/Archeos/sounds/325548/) | Archeos |
| `cry_4.ogg` to `cry_8.ogg` | [male pain sound effects.wav](https://freesound.org/people/rockittt/sounds/442288/) | rockittt |
| `cry_9.ogg` | [male_hurt7.ogg](https://freesound.org/people/micahlg/sounds/413183/) | micahlg |
| `cry_10.ogg` | [male_hurt2.ogg](https://freesound.org/people/micahlg/sounds/413178/) | micahlg |
| `crowd.ogg` | [G29-54-Men Yell Riot.wav](https://freesound.org/people/craigsmith/sounds/438414/) | craigsmith |

`tools/audio/cut.py` cuts, levels, and loops them from the pages' high-quality previews. All other sounds are synthesized by the
game (`src/app/Synth.cpp`, `src/app/BattleSounds.cpp`); a file of the same name here replaces one.
