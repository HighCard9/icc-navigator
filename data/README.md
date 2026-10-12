# Local map setup

Copy the complete `data/mmaps` folder from the working Navigator package here.
Expected content: `000.mmap`, `631.mmap`, 30 Stormwind regional `.mmtile` files
and 70 ICC `.mmtile` files. Do not mix newer mesh packs with this legacy dataset.
The loader checks format and binary layout.

`provenance.json` and `stormwind-provenance.json` retain the source revision,
file sizes and checksums. `mmaps/` is intentionally ignored by Git. See
`../SOURCES.md` for provenance and licensing scope.
