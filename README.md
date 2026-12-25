# GTA2 Respect

GTA2 Respect is a fork of [reG2](https://github.com/reG2-project/reG2), the native port of GTA2 built on [gta2_re](https://github.com/CriminalRETeam/gta2_re).

The project aims to expand GTA2 with modding support, custom maps, scenarios, and new gameplay mechanics.

## First feature — Custom maps with save support

Put each map in its own folder under `data/CustomMaps/`. Open **Play → Custom Maps** and select a folder. The game checks the map files and shows the map name in the Play menu.

Choose **Start Play in Area** to begin or **Load Game** to resume. Each player profile has one save per custom map, separate from campaign progress. To save, find a safe spot outside a job or frenzy and choose **Quit Game → Save and Quit**.

[Custom map setup and file requirements](port/docs/custom-maps.md)

<p>
  <img src="docs/images/pc_custom_maps_play.png" alt="Play menu with Custom Maps highlighted" width="49%">
  <img src="docs/images/pc_custom_maps_list.png" alt="Custom Maps list with Start Plaza selected" width="49%">
</p>

## License

Based on reG2, https://github.com/reG2-project/reG2

The port code and build workflows are licensed under the [GNU AGPL v3.0 or later](port/LICENSE), subject to the terms in [port/NOTICE](port/NOTICE). Third-party components retain their own licenses. The reconstructed game code in `Source/` is not covered by this license.

Grand Theft Auto and GTA2 are trademarks of Take-Two Interactive. This project is not affiliated with Rockstar Games or Take-Two Interactive.
