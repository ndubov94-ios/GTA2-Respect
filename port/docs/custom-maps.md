# Custom maps

Open **Play**, then **Custom Maps**. The game lists the folders in
`data/CustomMaps/` and creates that directory on first use if it is missing.
Select a folder and press Enter to validate and select it. The Play page shows
the selected map's name in place of Custom Maps. Use Start to begin a new game
or Load to resume the current profile's save. Load is unavailable without a
valid save. Select the map name again and choose **Return to campaign** to
restore the campaign options. Use the page controls
to browse longer lists. Exit on the error screen returns to the list, and Retry
checks the files again.

Each map folder must contain exactly one `.gmp` and one `.scr` file.
It can also contain one `.sty` file. Their names may differ. The style and
script must be compatible with the map. For example

```text
data/CustomMaps/My City/
    city.gmp
    city.sty
    missions.scr
    missions/
        job.SCR
```

If no local style is present, a single `.mmp` file can name a shared style
installed in `data/`, using `STYFile = bil.sty` in the `[MapFiles]` section.
The value must be a bare `.sty` filename. A local style takes precedence.
Other files, such as preview images, are ignored.

If the main script references separate mission scripts, place them in a
subfolder named after the main script's filename without its extension.
The example uses `missions/` for `missions.scr`.

The game checks resource presence, GMP structure and engine limits, the STY
header, the SCR string table and referenced mission files. These checks cannot establish mission or style
compatibility. Paths must fit within the game's 255-byte limit. Symbolic links
and Windows reparse points are ignored when listing map resources.

Custom sessions do not advance the campaign. Use **Quit Game**, then
**Save and Quit** to save outside a job or frenzy at a safe location.
Each profile has one save per map at
`player/custom/<map-name>/plyslotN.svg`. The folder name is the map's
identity. Starting again asks for confirmation before deleting that profile's
save for the map. Campaign saves remain in their original locations.
Changing map resources or scripts can make a save incompatible.
