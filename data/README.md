# Local map setup

Copy the complete `data/mmaps` folder from the working Navigator package here.
Expected bundled content: `000.mmap`, `631.mmap`, 30 Stormwind regional `.mmtile` files
and 70 ICC `.mmtile` files. Do not mix newer mesh packs with this legacy dataset.
The loader checks format and binary layout.

## Outdoor continents

Place the TrinityCore 3.3.5a version-5 outdoor dataset in `data/world/`
(preferred), `data/mmaps/`, or `mmaps/` beside the executable:

- `000.mmap` and Eastern Kingdoms `.mmtile` files
- `001.mmap` and Kalimdor `.mmtile` files
- `530.mmap` and Outland `.mmtile` files
- `571.mmap` and Northrend `.mmtile` files

If both a Stormwind subset and a full Eastern Kingdoms `000.mmap` are present,
Navigator loads the directory with more map-0 tiles. ICC remains `data/mmaps/631.mmap`.

`provenance.json` and `stormwind-provenance.json` retain the source revision,
file sizes and checksums. Map binaries are intentionally ignored by Git. See
`../SOURCES.md` for provenance and licensing scope.

## VMaps for fences and doodads

Outdoor `.mmtile` meshes omit many fences, posts, and M2 doodads. Navigator can
raycast TrinityCore 3.3.5a vmaps when they are present.

From a 3.3.5a client directory, using TrinityCore 3.3.5 tools:

1. Run `vmap4extractor` (maps should already be extracted).
2. `mkdir vmaps`
3. Run `vmap4assembler Buildings vmaps`
4. Copy the resulting `vmaps` folder to `data/vmaps/` or `vmaps/` beside
   `ICCNavigator.exe`.

The folder must contain `000.vmtree` / `001.vmtree` / `530.vmtree` / `571.vmtree`,
the matching `*_XX_YY.vmtile` files, and the `.vmo` model files. If those files
are missing, Navigator shows `VMaps missing: fences/doodads not detected` and
keeps using the navmesh only.

`ExtractWowMaps.exe` still extracts world-map artwork only. It does not build
vmaps.

## World and zone map artwork

Run `ExtractWowMaps.exe` on a WoW 3.3.5a `Data` folder to write
`data/worldmaps/worldmaps.json` and the stitched continent/zone PNGs. Navigator
loads that folder relative to the executable, the same way it finds `data/world/`.
See `worldmaps/README.md`.
