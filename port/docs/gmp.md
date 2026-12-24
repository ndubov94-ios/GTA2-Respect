# GMP inspection and local custom stages

The standard-library Python tool reads GMP files without modifying them. Run these commands from the repository root.

```sh
python3 port/tools/gmp_inspect.py inspect /path/to/map.gmp
python3 port/tools/gmp_inspect.py validate /path/to/map.gmp --json
```

Validation returns exit status 1 on errors and 0 on success. Diagnostics include absolute byte offsets. Unknown chunks and missing route data produce warnings. The tool supports GMP version 500 and limits input to 64 MiB and 4096 chunks.

## Format coverage

The header is `GBMP` followed by a little-endian 16-bit version. Each chunk has a four-byte tag, a little-endian 32-bit payload length and its payload.

| Chunk | Validation |
| --- | --- |
| DMAP | 256 × 256 column references, word and block counts, referenced column spans and block indices, engine allocation limits |
| ZONE | Variable-length names and rectangles within the map |
| MOBJ | Six-byte record alignment |
| ANIM | Six-byte headers and 16-bit frame arrays |
| LGHT | Sixteen-byte record alignment |
| RGEN | Fixed size expected by the engine |
| CMAP, PSXM, EDIT | Opaque payloads, skipped by the game loader |
| Other tags | Reported as warnings, payload not interpreted |

Validation does not establish route connectivity, validate individual object definitions or tile indices against a style, or prove that a script is compatible with a map. It does not repair or rewrite files. The engine's map loader does not validate the GMP header, so the tool conservatively accepts only the version tested here.

## Local first-stage override

Place your own GMP, a compatible STY and a compatible SCR in the game's `data/` folder. Names must contain only ASCII letters, digits, underscores or hyphens before the extension, with a maximum of 63 characters. The script must be built for the map and its resources.

```sh
python3 port/tools/gmp_inspect.py check-stage --root /path/to/game \
  --gmp custom.gmp --sty bil.sty --scr custom.scr
python3 port/tools/gmp_inspect.py launch --root /path/to/game \
  --game /path/to/reg2 --gmp custom.gmp --sty bil.sty --scr custom.scr
```

Use the executable inside `reG2.app/Contents/MacOS/` on macOS. The launcher checks the GMP, STY header and SCR size, then starts the game with `GTA2_CUSTOM_STAGE` set for that process. Select the first main stage in the campaign. The game checks the names and resource headers again before applying the override. If these checks fail, it logs the reason and uses the original stage. Other stages and saved-game loading retain their normal behavior. Without the environment variable, the original stage selection is unchanged.

This is a local development feature. It does not register a new campaign, validate mission semantics, or provide network distribution. Keep the custom files available when loading saves that reference them. Use a separate game folder or profile when experimenting with saves.

The existing `skip_frontend` debug setting also uses the override at startup. Without that setting, the override applies when the first main stage is selected in the campaign menu.

## Tests

With the port configured through CMake, run `ctest --test-dir <build-dir> -L maps --output-on-failure`. The Python tests can also run with `python3 -m unittest discover -s port/tools/tests`. Test fixtures are generated in memory or temporary directories and contain no game assets.
