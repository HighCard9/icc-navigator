# WoW 3.3.5a world and zone map artwork

ICC Navigator draws these files under the outdoor canvas when `worldmaps.json`
is present. The images are extracted from the user's own 3.3.5a client and are
not stored in Git.

From a folder that contains `ExtractWowMaps.exe`:

```
ExtractWowMaps.exe "D:\Download archive\World of Warcraft 3.3.5a\Data"
```

The extractor writes `worldmaps.json` and stitched `map<mapId>_<AreaName>.png`
files into `data/worldmaps/` beside the executable. Each PNG is the fully
explored map: the 12 base tiles plus every `WorldMapOverlay.dbc` overlay for
that `WorldMapArea`. Keep that folder next to `ICCNavigator.exe` with the rest
of `data/`. Re-run the extractor after upgrading so older undiscovered-base
PNGs are replaced.

If this folder is missing, Navigator falls back to the navmesh canvas and shows
a status hint. Navigation itself does not require the artwork.
