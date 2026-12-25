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

## World and zone map artwork

Run `ExtractWowMaps.exe` on a WoW 3.3.5a `Data` folder to write
`data/worldmaps/worldmaps.json` and the stitched continent/zone PNGs. Navigator
loads that folder relative to the executable, the same way it finds `data/world/`.
See `worldmaps/README.md`.
