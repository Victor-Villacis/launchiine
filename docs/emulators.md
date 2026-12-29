# Emulator library

## Browse game folders

Tap **Library** in the bottom left of the Classic home grid, or flick the right stick down from the grid in any layout. On a Wii Remote, bring the grid to the TV first. The Library button returns when a temporary status message clears. Recovery mode keeps the browser off.

Both screens show the same eight-tile page. Use the D-pad or left stick to move, **A** to open or start, **B** to back up one level and **L / R** to turn pages. A Wii Remote uses **− / +** to turn pages. You can also tap or point at the footer buttons. For an installed game, tap to highlight and tap the selected game to start. Point with a Wii Remote and press **A** once to highlight, then release and press **A** again with the same Remote. The **Start** footer uses the current selection.

| Folder | What belongs there |
| --- | --- |
| Wii U | Live titles classified as Wii U releases by the offline catalog, including games also sold digitally |
| eShop | Live titles classified as eShop releases |
| Virtual Console | Installed classics, including recognized NES and Super NES games |
| SD emulators | Standalone game files grouped by system. One file gets one cartridge tile. |
| Wii | Wii-mode software listed on the Wii U side, including recognized injects |
| Apps | Published Aroma apps and recognized channels |
| Other | Unclassified live titles and releases without reliable catalog metadata |

**Refresh** rebuilds these counts from the available Wii U list. Use it after a late USB scan. Live platform information takes priority for Wii mode and recognizable Virtual Console entries. Edition matches require a matching title ID and product code. An inject may still carry donor metadata. Categories describe release types. They cannot tell you how you bought a title, whether a valid ticket exists or whether it will run. USB and Console labels identify storage separately.

Choose **SD emulators → NES** to see individual files. The highlighted system shows its suggested app and native folder. An empty system offers setup help. Recognized imported systems appear alongside the six built-in ones. A selected game opens a compact details dialog with its location and available app actions. Check **Game information** for the local poster and file status. Selecting an app requires confirmation and a fresh file check. Pick the game again in the emulator. A hidden app may require the Homebrew Loader overlay.

The library uses temporary views. It leaves your saved Classic folders, Nintendo's menu and storage untouched. It requests installed icons only for the visible page and builds system lists on a worker. No automatic SD scan occurs at boot. Installed tiles go through the usual launch checks. Neither the offline catalog nor an installer can supply a launchable tile on its own.

### Advanced lists and filters

Open **ZL → Library and layout → Emulator library**. To reuse the grid search text, go through **ZR → Console library → Emulator library**. The Classic grid, theme and icon slots stay as you arranged them.

## Use native backup folders

You can browse compatible backups directly in each standalone Wii U app. Each of these apps includes its own emulator. None needs a separate RetroArch core. Use files from your own library. Keep any required firmware separate and follow the app's instructions. Neither the offline catalog nor these folders contain games.

| System | Standalone Wii U app | SD folder | Automatic scan |
| --- | --- | --- | --- |
| NES | [FCE Ultra GX](https://github.com/dborth/fceugx) | `sd:/fceugx/roms/` | .nes, .fds |
| Super NES | [Snes9x GX](https://github.com/dborth/snes9xgx) | `sd:/snes9xgx/roms/` | .sfc, .smc |
| GB, GBC, GBA | [Visual Boy Advance GX](https://github.com/dborth/vbagx) | `sd:/vbagx/roms/` | .gb, .gbc, .gba |
| Genesis / Mega Drive | [Genesis Plus GX ULTIMATE](https://github.com/cassiojsl/Genesis-Plus-GX-ULTIMATE-for-Wii-U/blob/wiiu-v1.4.0/wiiu/README.md) | `sd:/wiiu/apps/genplusultimate/roms/` | .md, .gen, .smd |

1. In the advanced list, open **Emulators & folders** to check the path for your system, even with no games or index. Use the standard directory or one subfolder, such as `vbagx/roms/gba/`. Keep files uncompressed for discovery. The emulator itself may accept additional formats.
2. After adding files, reopen **Emulator library**. With filters cleared, **SD backups** shows file entries separately from installed Virtual Console titles. **Browse games** shows both. The file count includes imported rows, which can be stale. Inspect **Game information → Location** to see the full path. A ROM adds no Wii U Menu icon.
3. **Open** uses a live homebrew listing and asks for confirmation. Select the game in the emulator. If [Homebrew on Menu](https://github.com/wiiu-env/homebrew_on_menu_plugin#usage) hides the apps, keep your current visibility settings. With [Homebrew Loader](https://github.com/Sudachi-E/Homebrew-Loader/tree/V1.7) installed, return to the grid and use its default **L + R + D-pad Down** overlay. Select the corresponding app. The overlay controls can be remapped. Hidden apps cannot be started from Launchiine's list. A folder hint does not prove an app is installed.

Opening the emulator browser runs the scan on a worker. Boot, grid browsing and idle frames do not scan these folders in Launchiine. Other plugins may search under `wiiu/apps` independently, so try a small Genesis set first. The scan reads names and file metadata and ignores hidden entries. It stops at 2,048 native files, 8,192 visited entries, 128 subfolders or 10,000 combined native and imported file entries. On a scan limit or error, the browser warns that the list can be stale and retains the last complete scan. A successful refresh replaces scanned rows. Back requests cancellation between filesystem calls. Keep the SD inserted while the console is on.

The [unofficial RetroArch Aroma 0.6 release](https://github.com/vbarros22/RetroArch/blob/wiiu-aroma-0.6/README.md#install) warns that changing games or cores can freeze a modified Launchiine build. Compatibility with this fork is unverified. Prefer standalone apps during hardware trials. No RetroArch installation or core switching is part of this setup.

## Search and launch

1. Use **Platform** or **Collection** to narrow the list. **Search games** matches names and metadata. Browse with the D-pad or jump by range.
2. Choose **Game information** for a poster and location. The browser tries a local game poster or an installed game's in-memory cover before falling back to the platform image. Each visit refreshes the installed titles. Reopen the browser after a late USB scan. Restart Launchiine to replace a previously loaded file index.
3. **Start installed game** uses the normal Wii U checks. The browser recognizes six Virtual Console platform families by product code, including digital `WUP-N-` codes. Injects can inherit a donor’s platform label. Live title IDs come exclusively from the console. No ROM index is needed for these entries. Uninstalled packages remain in **SD installers**.
4. For a standalone file, set **Preferred emulator** after selecting a platform or on an individual game. Launchiine tries the game choice, platform choice and imported suggestion in order among recognized apps currently visible through Homebrew on Menu. **Automatic** clears the override at that level. The file is checked for a matching size and the app is rechecked at handoff.
5. **Open** starts the emulator. Pick the game inside the app, using a playlist if available. The standard [Aroma RPX loader](https://github.com/wiiu-env/librpxloader) has no content argument on this route. An app name alone cannot verify its installed cores. A Wii-only emulator in vWii will not appear as an Aroma app.

## Controller checks

Select **Controller profile** from a game in this browser, an installed game in the offline search results or **Y** on an installed game in the grid. Choose a connected pad. The launcher saves the model, reported button labels and mapping source. It accepts the same configuration on another channel. It checks for a matching connected controller, without assigning a player slot. Battery changes do not trigger a warning.

On a mismatch, choose **Cancel**, **Check again**, **Controller Center** or **Continue once**. After pairing in Controller Center, go back and explicitly check again. Choose **Any controller** in the profile picker to clear the check. For actual in-game remaps use RetroArch presets below or configure the controller in Koopair. The launcher leaves Bluetooth settings alone.

Preferences use the shared or personal library’s `game-profiles.tsv`. The limit is 2,048 settings and 256 KiB. The writer verifies a temporary copy and checks for concurrent changes before replacing the file. A missing primary can use the previous file. An unreadable or corrupted store disables preferences and preserves normal game launches. Recovery mode bypasses controller checks and the emulator browser.

## Optional custom index on a Mac

For extra systems, custom artwork, metadata or playlists, use Python 3.9 or newer and local copies of your own games. Run from the repository on the Mac with a separate source folder for each platform. The builder reads filenames and sizes, with optional local metadata and artwork. It never opens the games, extracts archives, downloads content or installs anything. Keep the source folders, CSV, artwork and staging folder outside the repository.

## Create a staging folder

```sh
python3 -B tools/build_emulators.py \
  --source "nes=$HOME/Games/NES" \
  --source "gba=$HOME/Games/GBA" \
  --output "$HOME/Launchiine-stage-01"
```

Only specify platforms you have. Each source must contain at least one supported file. The output must be a **new** folder under an existing local directory, outside the source trees. The builder prepares everything in a temporary folder and publishes the complete package in one rename. Use a different output name for each refresh. On case-insensitive volumes, changing capitalization still points to the same folder. The builder checks directory identities before scanning.

The output contains `wiiu/launchiine/emulator-v1.tsv`. It does **not** include games, companion files, BIOS files, emulator apps or cores. Game paths describe the intended `sd:/roms/<platform>/` layout. For example, `$HOME/Games/NES/Puzzle/Blocks.nes` corresponds to `sd:/roms/nes/Puzzle/Blocks.nes`. Preserving that relative path and file size matters. A match cannot prove content integrity or emulator compatibility. Keep all tracks referenced by a CUE sheet together.

## Supported inputs

File extensions are case insensitive. The third column lists optional emulator display names accepted by the builder. A preference only suggests a matching app when available.

| Platform | Extensions | Display names |
| --- | --- | --- |
| `nes` | nes, fds | RetroArch, FCE Ultra GX, FCEUGX |
| `snes` | sfc, smc | RetroArch, Snes9x GX, Snes9xGX |
| `gb`, `gbc` | gb and gbc respectively | RetroArch, VBA GX, VBAGX, Visual Boy Advance GX, mGBA, Gambatte |
| `gba` | gba | RetroArch, VBA GX, VBAGX, Visual Boy Advance GX, mGBA, NooDS |
| `genesis` | md, gen, smd | RetroArch, Genesis Plus GX |
| `n64` | z64, n64, v64 | Our64 |
| `nds` | nds | NooDS |
| `pce` | pce | RetroArch |
| `psx` | cue, chd, pbp | RetroArch, WiiUStation, PCSX-ReARMed |
| `arcade` | zip, 7z | RetroArch, FinalBurn Neo, FBNeo |

Subfolders are included. Hidden items such as macOS sidecars and nonmatching extensions are ignored. Overlapping or repeated sources, symlinks, common removable-media roots, nonregular or empty game files, unsafe FAT paths and duplicate normalized paths are rejected. Keep individual files under 4 GiB. Relative paths allow 512 UTF-8 bytes, with at most 255 bytes per component. Avoid leading dots or spaces, trailing dots or spaces and control characters.

## Customize selected games

All options after `--source` in this example are optional except `--output`.

```sh
python3 -B tools/build_emulators.py \
  --source "nes=$HOME/Games/NES" \
  --source "gba=$HOME/Games/GBA" \
  --metadata "$HOME/Games/games.csv" \
  --prefer 'nes=RetroArch' \
  --platform-art "nes=$HOME/Games/Art/NES.png" \
  --playlists \
  --output "$HOME/Launchiine-stage-02"
```

The UTF-8 CSV needs only the `platform` and `path` headers. Include one row per override and omit unused columns. Each row must match a source file. The following examples use fictional names.

```csv
platform,path,title,publisher,genre,year,players,collection,emulator,art,core,remap
nes,Puzzle/Blocks.nes,Blocks,Studio,Puzzle,1991,2,Family,RetroArch,Art/Blocks.png,FCEUmm,swap-ab
gba,Racing.gba,Weekend Racing,,Racing,2004,1,Weekend,mGBA,,,
```

- `path` is relative to that platform’s source folder. `art` is relative to the CSV folder. Use forward slashes. Absolute paths and parent traversal are rejected.
- The file stem supplies the default title. A per-game `emulator` overrides `--prefer`. Use the exact display names above. Leave preferences empty for no suggestion.
- Limits are 255 UTF-8 bytes for title, 128 each for publisher and genre, and 96 each for collection and emulator. Year accepts four digits from 1000 through 9999. Players accepts 1 through 99. Blank fields are allowed.
- The builder accepts preconverted LCV1 artwork directly. PNG and JPEG conversion requires ImageMagick 7 with `magick` on PATH. It scales front-cover images to fit 480 × 1024 while preserving aspect ratio. Each input is limited to 16 MiB. The output uses big-endian LCV1 dimensions and RGB565 pixels compatible with [Launchiine’s cover reader](../src/game/GameDb.cpp).
- Game covers are staged as `wiiu/launchiine/emulator-art/<key>.lcv`. Platform fallback covers use `<platform>.lcv` in the same directory.

## Optional RetroArch files

For playlists and remaps, keep the complete game path, including `sd:/roms/<platform>/`, within **511 UTF-8 bytes**. [RetroArch on Wii U reserves 512 bytes](https://github.com/libretro/RetroArch/blob/master/libretro-common/include/retro_miscellaneous.h#L135-L151) including the terminator. Shorten long folder names or omit those exports to retain the index’s 512-byte relative path limit.

**Playlists.** `--playlists` stages `retroarch/cores/playlists/Launchiine - <platform>.lpl` for each selected platform with a RetroArch entry above. The [JSON playlists](https://docs.libretro.com/guides/roms-playlists-thumbnails/#json-playlist-format) use `sd:/roms/` paths and `DETECT` for core and checksum. RetroArch can prompt for an installed core. A path containing `#` is ambiguous with an archive member and stops playlist generation. These paths follow the [RetroArch Wii U defaults](https://github.com/libretro/RetroArch/blob/master/frontend/drivers/platform_wiiu.c). Customized installation paths may differ.

**Per-game controls.** Only a CSV row with both `core` and `remap` generates a player-one remap. Use the exact library name reported by the installed RetroArch core, such as `FCEUmm`. The builder checks the name’s syntax without inspecting your console. The core name must start with a letter or digit, use at most 96 ASCII characters and contain only letters, digits, spaces, single dots, parentheses, plus, underscore or hyphen.

| Preset | RetroPad buttons exchanged |
| --- | --- |
| `swap-ab` | A and B |
| `swap-ab-xy` | A and B, X and Y |
| `swap-lr` | L and R |

Each file goes under `retroarch/config/remaps/<core>/<game filename without extension>.rmp`. The display title is independent of this filename. Presets use [RetroPad button IDs](https://github.com/libretro/RetroArch/blob/master/libretro-common/include/libretro.h#L333-L364). They apply inside RetroArch and leave Bluetooth pairing and system controls alone.

RetroArch can also apply [content-directory and core-wide remaps](https://github.com/libretro/RetroArch/blob/master/configuration.c). To avoid changing unrelated games, the builder rejects ambiguous game basenames even if only one game requested a remap. It also rejects basename collisions with a content folder or the relevant core name, inconsistent case for a core, archived games and paths containing `#`. Check any existing remaps before deploying. Automatic remap loading must be enabled and controller-specific remap sorting can change the expected directory. Confirm the selected core, game and controls on hardware.

## Format and verification

The UTF-8 LF index accepts 1 through 10,000 rows and at most 4 MiB including the header. The first line contains `LUE1`, the row count and an eight-character uppercase hexadecimal CRC32 of the following bytes, separated by tabs. Every row contains 11 tab-separated fields in this order.

```text
key  platform  relative-path  title  publisher  genre  year  players  collection  preferred-emulator  bytes
```

The 16-digit uppercase key uses the first eight bytes of SHA-256 over `platform/` plus the case-folded, NFC-normalized UTF-8 relative path. Changing metadata or moving the Mac source folder preserves keys. Renaming or moving a game within its source folder can change its key. This is a path identifier, independent of file contents.

Run `python3 -B tests/test_build_emulators.py` for local synthetic tests. The ImageMagick conversion test skips when the utility is unavailable. Neither the tests nor the builder require a connected console or SD card.

## Console validation

Use an installed Virtual Console title first, with the optional file index absent. Verify its platform and title ID, launch, then close normally. Repeat with a late USB drive. Test one known standalone game, a missing file and an unavailable preferred app. Confirm which app opens and which playlist entry it can play. Check a disconnected pad, a changed mapping and personal-library isolation. Test remaps on a single known core before expanding to other games. Cemu tests menu navigation with synthetic entries. Real homebrew handoff, core support, controllers, USB timing and return behavior require the console.
