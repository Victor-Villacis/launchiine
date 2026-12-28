**Launchiine beta for Aroma** builds on [Maschell’s original project](https://github.com/wiiu-env/launchiine) and the [vbarros22 continuation](https://github.com/vbarros22/launchiine).

## Optional Plaza Studio

- Download the separate `plaza-studio-<version>.zip` for this build and open `Plaza Studio.html` on your computer. Mix up to eight residents, choose a scene and turn motion on or off. The ZIP includes six ready-made sets.
- Save smaller packs with lossless compression. Keep using older packs without conversion. For earlier launchers choose **How to use → Save compatible pack**. Select Classic with motion on first if the older build only reads LPR1.
- Only your chosen `residents.lpr` belongs under `wiiu/launchiine/`. The normal launcher update preserves this file.

## System apps and faster switching beta

- Find Mii Maker and other detected system titles under **ZL → System apps**. Open the original Wii U Menu once for Wii channels, the profile Mii, WaraWara Plaza or physical discs.
- Swap one live grid with the details pane. Page, search context and loaded artwork move together. Repeated swaps no longer trigger an immediate write for each press.
- Open **ZR → Previous game** to check another recent game's ID and location before starting. Save and close the running game via HOME first.
- Share validated icon cache bytes, load only needed Mii portraits and signal background jobs to finish together. Disabling Grid animation now skips the homebrew splash. Console timings and real app launches still need [hardware validation](https://github.com/Victor-Villacis/launchiine/blob/master/docs/usb-startup.md#system-shortcuts-and-switching).

### Stability and large libraries

- Prevent blank pages after a long jump or filter change. Reset video state on foreground return and skip offscreen grid columns.
- Bound large artwork and catalog records, prioritize the newly selected cover and stream icon-cache writes through at most 256 KiB of working memory.
- Reuse the common dialog panels after the first open and release the menu's child controls and shared image references on shutdown.
- Keep the automated Cemu workload separate from the normal menu and helper. It uses only synthetic titles and never starts a game.

## Search and readability beta

- Press **+** to search by name or initials and again to edit. Use **ZR** in results to change platform, storage or sort order. Tap **Clear** or press **B** to leave.
- Pin one search per library for startup. Unpin before returning to an older build if it needs to read the same preferences.
- Choose **ZL → Themes → Typeface** for Automatic, Classic or Atkinson Hyperlegible. The setting applies to every theme and user after the menu restarts.
- Reuse poster keys on unchanged pages and defer search artwork until needed. Console frame times and controller input still need hardware checks.

## Player dashboard beta

- Choose Classic, Rows or Covers and optionally keep separate preferences per Wii U user.
- Browse installed titles by platform and storage. Use Controller Center to see physical button names on supported Bloopair controllers.
- Review play activity and plugin files from System dashboard. After two incomplete starts, Launchiine tries a quiet Classic view.
- Test paired updates using the [staging and recovery guide](https://github.com/Victor-Villacis/launchiine/blob/master/docs/player-dashboard.md). This build still needs console validation.

### Review fixes

- Reach every item in a row with the arrows or shoulder buttons. Preserve covers when revisiting a page.
- Keep short name searches separate from platform filters. Return to the correct menu after browsing platforms.
- Mark uncertain remaps with a question mark, handle disconnects and keep a way out of button testing.
- Keep the user picker available when a recovery handoff fails. Block updates if either previous file remains.

## In this fork

- Use **ZR** or **ZL → Quick menu** for favorites, recent launches, page jumps and search. Game update checks now live under **Library and layout**.
- Switch controller hints, music, effects, grid motion and recent history in **Menu preferences**. Tap a visible hint or a page dot on the active grid.
- Prevent early audio callbacks from using the sound handler before it is ready. Both menu sound options remain on by default.
- Browse large libraries, search by product code or title ID, save positions and group by storage.
- Track delayed USB games and inspect scan timing, recent frame times and cover activity under **ZL → Library and layout**.
- Use **ZL → Themes** to preview and switch between Light, Dark, Midnight and Retro 90s.
- Compare patch versions, open supported system apps and review Wii display options before launch.
- Share icon geometry, stream GameTDB records and rebuild the details layer after returning from a system app.

## Installation and recovery

Use the matching `men.rpx` and `launchiine_helper.wps` from the same build. Preserve any existing menu and helper first. Check for an interrupted menu handoff before replacing files. Read the [installation and rollback instructions](https://github.com/Victor-Villacis/launchiine#install-a-test-build) and [console test plan](https://github.com/Victor-Villacis/launchiine/blob/master/docs/usb-startup.md). This beta still needs hardware verification.

## Earlier upstream changes

### New in v0.4
- **Dark theme:** The original Light and Dark choices remain available under **ZL → Themes**.
- **Your own font:** `font.ttf` (or `.otf` / `.ttc`) in `sd:/wiiu/launchiine/`. A broken file or a font without Latin letters is ignored.
- **Covers GameTDB doesn't have** are remembered for a week instead of being asked for again (up to 21 requests per game) at every start.
- **Long descriptions** use the space down to the bottom of the screen: with a wider font (your own `font.ttf`) the text was cut off with "..." too early.
- **Fewer SD card reads:** the covers of the page and the two next to it now all fit in memory, so paging back and forth no longer reads the same covers again.

### New in v0.3.3
Fixes from the first tester feedback.

- **Changing pages from any row:** right on the right column (and left on the left column) now reaches the next page from every row. Before, it only worked from the top row when the next page had fewer titles – often the last page.
- **Wii Remote pointer:** with the grid on the GamePad, the TV only shows the game info, so the pointer had nothing to click there and A started the game selected on the GamePad. A with the pointer on the TV now brings the grid to the TV, where the pointer selects and starts titles.
- **Wii Remote menu:** HOME opens the system's HOME Menu (the system keeps that button), so **B on the main grid** now opens the launchiine menu (System Settings, original Wii U Menu). In a folder or a search B still goes back.
- **Search bar:** while a search is shown, the bar at the bottom shows the searched words in quotes with a back tab, like in a folder. B or the back tab leaves the search and keeps the selected title (before, the only way out was an empty search).
- **L / R no longer get stuck:** after L went to the first page (or R to the last one), the next press was ignored, which looked like L had stopped working. The same happened to the back tab of folders. Both fixed – this bug came from the original launchiine.
- **Info screen:** an empty icon tile could show over the cover for a moment; the icon is now hidden whenever a cover is shown.
- **Pairing controllers:** the README explains it – HOME → *Controller Settings* → *Pair*, like on the original menu.

### New in v0.3.2
### Wii and GameCube games
- **Display option like the Wii U Menu:** Wii Virtual Console titles and injects (also GameCube games through Nintendont) ask how to play before they start – GamePad as a controller, TV only, TV and GamePad, or GamePad only. The last choice of every game is remembered.
- **Covers and info for injects:** GameCube games are found on GameTDB now (the database is downloaded with GameCube and WiiWare games), with high quality covers; names are compared word by word, so small differences ("Zero" / "0", roman numbers, missing words) don't matter.

### Pro Controller, Classic Controller and Wii Remote
- **Wii U Pro Controller and Classic Controller:** all buttons and both sticks work, everywhere – the grid, folders, dialogs, the keyboard.
- **Wii Remote** (with or without Nunchuk), buttons like in the Wii U Menu: 1 switches the screens, 2 moves a title / creates a folder, - and + change the page. The pointer works on the TV (new pointer graphics).
- The wireless controllers control the grid wherever it is (GamePad or TV).
- The **keyboard** (search, folder names) can be used with the controller that opened it, on the TV; B closes it.
- **Folder settings** are in the ZL menu inside a folder, for controllers that can't tap the wrench.
- No button hints on screen anymore, like in the Wii U Menu – the switch button shows its button (X, or 1 for the Wii Remote). The controls are in the README.

### Sounds and starting games
- **Menu sounds:** own, synthesized sounds for moving the selection, changing pages, folders, dialogs. Each one can be replaced with your own file in `sd:/wiiu/launchiine/sounds/`.
- **Your own music:** `music.mp3`, `music.ogg` or `music.wav` (up to 5 MB) in `sd:/wiiu/launchiine/`.
- **Games start with their own intro** like in the Wii U Menu: boot image with its animation and the boot sound.

### Fixes
- On the TV the folder bar stayed on screen, folders opened and closed again with the Pro Controller, a moved title stayed outside its folder and the Homebrew folder looked empty – all fixed.
- X (switch screens) always brings the game info back to the TV; the ZR mirror mode is gone.
- The Wii / GameCube database download is no longer cut off after 2 minutes.

## Changes in v0.3 / v0.3.1 (since v0.2.1)

### Looks like the Wii U Menu
All graphics are new drawings, no Nintendo files are included.
- **Light theme** like the original: bright background with floating bubbles, glass tiles behind every icon, cyan selection frame with a *Start* band.
- **Name bubble** over the selected icon (below it on the top row) instead of a title bar.
- **Paging like the original:** the neighbouring pages peek in at the screen edges, big white page arrows, page dots and eased scrolling.
- **Folders like the original:** folder icon in the folder color with a 3x3 grid and the folder's name, colored background inside the folder, name bar at the bottom with a settings (wrench) and a back tab.
- **Dialogs like the original:** white panel, dark header, glossy options with selection brackets and a *Back* button; light user picker.
- **Your Mii** in the top left corner in a glass tile, with a badge for accounts linked to an online network (Nintendo Network / Pretendo).
- **Sharper on the TV:** rendered at the console's resolution (1080p when set) with higher resolution tiles; the GamePad layout stays the same.
- Button hints at the bottom of the GamePad: *A Open · B Back · Y Move / New folder · + Search · X Screens · - User · L/R Pages · ZL Menu* (removed again in v0.3.2, like the Wii U Menu).

### TV view with game info (new)
- The TV shows the selected game's **cover, title, publisher, year, genre, players and official description** from [GameTDB](https://www.gametdb.com), in the console language with English filling in missing translations.
- Downloaded once and kept on the SD card (`sd:/wiiu/launchiine/`); covers of the pages around the selection are kept in memory, so they show up almost instantly.
- eShop games are found by their short GameTDB id; Virtual Console injects are looked up by name.
- Homebrew, system apps and games without a cover show their icon instead.
- Smooth: the background and texts are drawn once and reused, no stutter while browsing or changing pages.

### Switch screens (new)
- **X** or the new button in the top right corner swaps the screens like the Wii U Menu: the icon grid on the TV and the game info on the GamePad – for playing with a Pro Controller or Wii Remote.
- The choice is remembered across restarts.

### New features
- **User folders:** create your own folders, move titles in and out with Y, rename, delete and **change the folder color**. The fixed *System* and *Homebrew* folders stay.
- **Accounts (experimental):** the current user's Mii on screen, a user picker (- or a tap on the Mii) and the question at boot when the console has no default account. Only tested with a single account – please report how it works for you.
- **Game update notice:** launchiine checks Nintendo's title version list; titles with a newer update get an orange badge and *Update available* (only announced, not downloaded).
- **Original Wii U Menu:** ZL opens a small menu with *System Settings* and *Original Wii U Menu*. The original menu starts once; the included `launchiine_helper.wps` plugin brings launchiine back for the next start.
- **Touch:** tap an icon to select it, tap the selected icon to open it; folder buttons and dialogs work by touch.
- Works with the GamePad's **Quick Start Menu** (handled by Aroma).

### Faster and more stable
- **Icon cache** on the SD card (in addition to the name cache): the menu is complete in well under a second; cached icons are checked against the real files in the background.
- The hidden screen is no longer drawn, and slow frames are written to the network log to track down stutter.
- Fixed the frame timing of the main loop.
- Faster SD card reads (large blocks).

### Removed
- The settings tab (gear) – ZL opens the menu instead, the corner now belongs to the Mii.

## Already in v0.2.1 (since Maschell's WIP)
- Fixed the random freezes and crashes (icon loader threading, GPU commands from a second thread, GUI objects deleted on another thread, file reads overwriting neighbouring memory, hangs on exit).
- GamePad controls (D-pad / left stick, A, L/R pages); alphabetical order by full name, system apps first.
- Fixed *System* and *Homebrew* folders; homebrew from `sd:/wiiu/apps` (`.rpx` / `.wuhb`) via Aroma's homebrew_on_menu plugin.
- Search (+): short and full names, ignores case, accents and punctuation, also finds titles inside folders.
- Names cached on the SD card; opens on the last started title; names in the console language.

### Known limitations
- The Wii U Menu's own music and sounds are not included (no Nintendo files) – you can add your own.
- Starting a Wii U game shows the system's loading screen before the game's intro.
- No Wara Wara Plaza.
- Some games have no cover or description on GameTDB; injects are found by their name, so a name far from the GameTDB title is not found.
- Updates are only announced, not downloaded.

Tested on a Wii U with the latest system update and the latest Aroma (November 2026), also together with Pretendo Network / Inkay.

Please report problems with the network log attached – see the README for a one-line log receiver.

*Developed with AI assistance (Claude by Anthropic) and tested on a real console. All credit for launchiine, Aroma, Mocha and libgui goes to Maschell and the wiiu-env contributors.*
