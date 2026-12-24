# Custom maps

Open **Custom Maps** from the start menu. The game lists the folders in
`data/CustomMaps/` and creates that directory on first use if it is missing.
Select a folder and press Enter to validate and start it. Use the page controls
to browse longer lists. Exit on the error screen returns to the list, and Retry
checks the files again.

Each map folder must contain exactly one `.gmp`, one `.sty` and one `.scr`
file. Their names may differ. Other files are ignored. The style and script must
be compatible with the map. For example

```text
data/CustomMaps/My City/
    city.gmp
    city.sty
    missions.scr
    missions/
        job.SCR
```

If the main script references separate mission scripts, place them in a
subfolder named after the main script's filename without its extension.
The example uses `missions/` for `missions.scr`.

The game checks resource presence, GMP structure and engine limits, the STY
header, the SCR string table and referenced mission files. These checks cannot establish mission or style
compatibility. Paths must fit within the game's 255-byte limit. Symbolic links
and Windows reparse points are ignored when listing map resources.

Custom sessions currently do not save or advance the campaign. Per-map saves
are planned separately. Campaign saves remain available when playing campaign
maps.
