TrinityCore 3.3.5 mapextractor and mmaps_generator, commit b9df29855592a423de42c4b86a794b446c7416b5.

Run from the WoW folder that contains Wow.exe, Data, and the existing vmaps folder.

run-maps.cmd extracts only maps\ terrain files and writes maps-extract.log.

run-mmaps-farm.cmd builds map 0 tiles for the Elwynn farm spot only.
--tile takes tileX,tileY. Map and mmtile names are map + tileY + tileX.
The farm block is --tile 31..33,49..51 and writes 0004931.mmtile through 0005133.mmtile.
The script stops if a tile exits with an error or if that .mmtile was not written.
Both slope limits are 50 degrees, the player walk limit. The generator default of 55 lets in slopes a player slides down.

mmaps_generator needs maps\, vmaps\, mmaps\, and dbc\LiquidType.dbc.
Copy the resulting 000.mmap and .mmtile files into Navigator data\mmaps.
