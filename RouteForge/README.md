# RouteForge 2

Run the build from the [main guide](../README.md) first.

1. Put one CSV per zone in `bin/RouteForge/zones/`. Use the header `map,kind,x,y,z`, map ID `571`, kind `herb` or `ore` and world coordinates in yards. The filename becomes the zone name.
2. Open `bin/RouteForge.exe`. Choose a zone, profession and search radius. Start with 110 yards.
3. Open the newest folder in `bin/RouteForge/output/`. Check `Preview.svg` and `Route.txt`. Green dots are herbs and orange dots are ore.
4. In Navigator, select **Gather → Load loop** and open the XML while in Northrend. Match your resource filters to the route.

If you only get a preview, RouteForge could not verify the loop. Check the area's terrain tiles and collision models under `bin/data/maps` and `bin/data/vmaps`. A checked loop still can't predict active spawns, moving objects or flight restrictions.

## Optional CSV import

With Python 3.9 or newer, save a compatible [AzerothCore gameobject SQL dump](https://github.com/azerothcore/azerothcore-wotlk/blob/master/data/sql/base/db_world/gameobject.sql) as `db.sql` in the repository root. Run `python RouteForge/source/import.py` there. This writes nine zone files, replacing same-named CSVs. Back up custom edits first.

The importer expects one tuple per line with map and zone in columns 3 and 4 and coordinates in columns 8–10. It merges same-kind sites within five yards. If present, `observed.csv` adds local Sholazar observations in the same CSV format. Check the printed counts before using the files.
