# ICC Navigator — WoW 3.3.5a Gathering Bot

[![Release](https://img.shields.io/github/v/release/HighCard9/icc-navigator?label=Release&color=2563eb&style=flat)](https://github.com/HighCard9/icc-navigator/releases/latest)
[![Windows downloads](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2FHighCard9%2Ficc-navigator%2Fdownload-stats%2Fwindows.json)](https://github.com/HighCard9/icc-navigator/releases)
![README views](https://komarev.com/ghpvc/?username=HighCard9-icc-navigator&label=README%20views&color=2563eb)

[![Stars](https://img.shields.io/github/stars/HighCard9/icc-navigator?label=Stars&color=2563eb&style=flat)](https://github.com/HighCard9/icc-navigator/stargazers)
[![Forks](https://img.shields.io/github/forks/HighCard9/icc-navigator?label=Forks&color=2563eb&style=flat)](https://github.com/HighCard9/icc-navigator/forks)
[![Watchers](https://img.shields.io/github/watchers/HighCard9/icc-navigator?label=Watchers&color=2563eb&style=flat)](https://github.com/HighCard9/icc-navigator/watchers)
[![Open issues](https://img.shields.io/github/issues-raw/HighCard9/icc-navigator?label=Open%20issues&color=2563eb&style=flat)](https://github.com/HighCard9/icc-navigator/issues)
[![Last commit](https://img.shields.io/github/last-commit/HighCard9/icc-navigator?label=Last%20commit&color=2563eb&style=flat)](https://github.com/HighCard9/icc-navigator/commits/main)

ICC Navigator automates Mining and Herbalism in World of Warcraft: Wrath of the Lich King (WotLK 3.3.5a). It follows gathering routes, steers around terrain and resumes gathering after combat. The included RouteForge 2.1 tool builds Northrend routes from local herb and ore locations.

[Join the support Discord](https://discord.gg/QQkmWdKJ96) · [RouteForge guide](RouteForge/README.md) · [CPAL 1.0](LICENSE)

## Intended use

Use this project to test route planning and automated gathering on a private or local server where you have permission. Navigator reads client memory and can load a 32-bit input DLL into the game. It targets the Windows 3.3.5a client, build 12340. Other builds may fail verification.

## Windows setup

[Download Navigator with setup](https://github.com/HighCard9/icc-navigator/releases/download/v0.25.1/ICC-Navigator-0.25.1-Windows-x64.zip). Extract the entire ZIP to a writable folder outside WoW. Open `ICCNavigator.exe`. On a new installation, choose your 3.3.5a game folder, select your areas and click **Set up maps**. The wizard reads the local game archives and puts the results beside Navigator. Allow at least 6 GB free. Building large areas can take hours.

Run `NavigatorSetup.exe` again to add an area or repair generated files. Completed stages are cached in `.setup`. Stopping during a stage means that stage starts over. Keep the cache for faster repairs and access to backups of replaced files. Setup supports Northrend, Eastern Kingdoms, Kalimdor, Outland and Icecrown Citadel.

## Build on Windows

Install [Zig 0.13.0](https://ziglang.org/download/#release-0.13.0) for 64-bit Windows and add its folder to PATH. Open PowerShell in the repository root and run

```powershell
.\build.ps1
```

If Zig isn't on PATH, run `.\build.ps1 -Zig "C:\Tools\zig\zig.exe"` with your own path. The script runs offline checks and builds the programs in `bin`. Keep `ICCNavigator.exe`, `ICCInputHost32.exe` and `ICCInput32.dll` together.

The standard build uses your existing map files. The [Windows release](https://github.com/HighCard9/icc-navigator/releases/tag/v0.25.1) includes a Tools folder and a separate source archive for the TrinityCore tools. For the optional wizard, run `./build.ps1 -ExtractionTools "C:\Tools\TrinityCore"` with the four supported 3.3.5 Windows extractors and their `licenses` directory. The build checks the exact SHA-256 values in `tools/SetupEngine.cs` before copying any executables. Use the 64-bit .NET Framework 4.x compiler on Windows. Third-party executables and game data are excluded from Git.

## First run

1. Run the wizard if included, or copy your compatible `maps`, `vmaps` and `mmaps` folders into `bin/data/`. Keep the model files with their tiles.
2. Log in to your character. Bind **2** to Wrath or your attack, **3** to a self-heal and a separate key to your flying mount. Close chat.
3. Open `bin/ICCNavigator.exe`, click **Refresh**, select the client and click **Attach**.
4. Open **Route** and select your map. Draw a short loop or click **Load loop**. In **Gather**, check your mount key and resource filters.
5. Click **Start gathering** and watch the first loop. **Press F8 to stop.**

## Notes

- Navigator waits for casting to finish before tapping **3** once after combat. Check your bindings if no cast starts.
- For map artwork, run `.\bin\ExtractWowMaps.exe "C:\Games\WoW\Data"` with your local client path. This writes `bin/data/worldmaps`. Flight planning still needs terrain and collision files.
- For help, share your build, zone and steps to reproduce in [Discord](https://discord.gg/QQkmWdKJ96). Remove character names, account details and personal paths from logs first.

## License and attribution

**ICC Navigator and RouteForge created by HighCard9**

Original project code in this release uses the [Common Public Attribution License 1.0](LICENSE). Commercial use is permitted under its terms. Display the full Exhibit B credit prominently at each graphical launch, including in larger works. Keep the required notices and provide covered source as described in sections 3 and 15. Versions previously released under MIT retain their MIT permissions.

See [third-party notices](SOURCES.md) for dependencies and external data.
