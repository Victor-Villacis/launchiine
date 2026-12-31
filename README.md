# Launchiine for Wii U

[![Build](https://github.com/Victor-Villacis/launchiine/actions/workflows/build.yml/badge.svg)](https://github.com/Victor-Villacis/launchiine/actions/workflows/build.yml) · [All branch builds](https://github.com/Victor-Villacis/launchiine/actions/workflows/build.yml) · [Console test plan](docs/usb-startup.md) · [Development guide](docs/architecture.md)

Launchiine replaces the Wii U Menu while [Aroma](https://aroma.foryour.cafe/) is running. Browse a large library on the GamePad or TV, search across folders, and see the selected game's cover and details on the other screen. Its own 15-icon pages let you browse past the original menu's 300-icon cutoff. Switching back leaves the original menu and its limit in place.

**Beta for hardware testing.** Host tests exercise page edges through 4,096 entries, deferred icon scheduling through 1,000, and launch decisions around the 300-title boundary. This fork still needs testing on a physical Wii U. Start with your existing library and a known-working game. Listing a title cannot establish that it will launch, repair damaged data or restore a missing purchase authorization.

| Midnight | Retro 90s |
| --- | --- |
| ![Midnight grid above a mountain lake](docs/themes/midnight.png) | ![Retro 90s grid against a neon skyline](docs/themes/retro90s.png) |
| ![Midnight game detail preview](docs/themes/midnight-details.png) | ![Retro 90s game detail preview](docs/themes/retro90s-details.png) |

These design previews use sample icons and a fictional game. Launchiine displays your installed icons and available covers. [Light](docs/screenshots/grid-light.png) and [Dark](docs/screenshots/grid-dark.png) are also included.

[Player dashboard](#player-dashboard) · [Search](#find-a-game) · [Offline library](#offline-library) · [Install](#install-a-test-build) · [Controls](#controls) · [Quick menu](#quick-menu) · [Wii U features](#wii-u-features-and-game-switching) · [Covers](#covers-and-offline-use) · [Diagnostics](#read-the-diagnostics) · [Rollback](#return-to-the-original-menu) · [Build](#build-and-test)

## Player dashboard

See the [desktop beta guide](docs/desktop.md) for startup, account and return behavior. [System apps](docs/system-integration.md) explains native shortcuts, original-menu handoffs and the hardware checks for each one.

**ZL → Library and layout → Dashboard and profiles** switches between **Classic**, **Rows** and **Covers**. Classic is the default. Rows gives Favorites, Recent and Library separate horizontal lists. Choose which comes first. In Rows, L/R and the side arrows move five places within the active collection. Page dots and **Jump to page** still use the full list in groups of 15. Covers shows cached posters with icon fallbacks. Use **Next** for more settings on long menus.

**Browse by console.** On the Classic home grid, tap **Library** at the bottom left or flick the right stick down. The same full-screen folders appear on both displays. Choose **Virtual Console** for installed classics, or **SD emulators → NES** for one cartridge tile per SD game. **B** takes you back one level. Your original grid, icon order and folders stay in place. [How the folders work](docs/emulators.md#browse-game-folders).

**Keep Classic and change the other screen.** Flick the right stick left or right for game details, a [living plaza or a cover gallery](docs/plaza.md). Flick up or choose **ZL → Library and layout → Change view** to save your choice. You can also put visitors behind the grid. Choose **Plaza setup** in the same menu for the original visitors, eight arcade heroes, both groups or [your own artwork](docs/plaza.md#choose-who-walks-around-the-plaza). Existing profiles keep the original visitors.

**Make the plaza yours.** In the offline [Plaza Studio](docs/plaza.md#plaza-studio), choose Classic, Market Day, Sky Islands or Lantern Lane. Pick up to eight of the 48 characters and turn motion on or off. **Save pack** creates a single losslessly compressed file when that saves space. Use **How to use → Save compatible pack** for an older launcher. You can also choose a scene on the console with **Plaza setup → Scene** and keep the built-in visitors. Download the matching optional **plaza-studio** ZIP from a release or successful Build. It includes [six ready-made sets](extras/plaza/README.md). The standard update leaves your lineup alone.

| Midnight · Rows | Retro 90s · Covers |
| --- | --- |
| ![GamePad in Cemu with three horizontal collections](docs/themes/dashboard-rows.png) | ![GamePad in Cemu with covers 301 through 315](docs/themes/dashboard-covers.png) |

These GamePad captures use synthetic titles in Cemu. Start with the [ordered roadmap](ROADMAP.md) and [hardware checklist](docs/player-dashboard.md).

- Choose **Use my own library** to give the current Wii U user a fresh favorites list, history, layout and menu preferences. Switch back to shared at any time. Installed games, folders, icon order, theme and covers remain shared.
- Choose **Browse by platform** under **Library and layout** or press **+** to search. Try `@usb mario`, `@snes` or `@homebrew`. Injects may inherit the original game's platform. Open **Emulator library → Emulators & folders** for native backup paths, or **SD backups** to browse just the file entries. [Platforms, artwork and setup](docs/emulators.md).
- Highlight an installed game and press **Y → Controller profile** to check your preferred pad and button labels before launch. Choose **Any controller** to remove the check.
- Open **ZL → Controller Center** to pair, check battery levels and test physical buttons. Recognized Bloopair controllers get PlayStation or Xbox prompts. Select **Refresh connected devices** after changing mappings in Koopair. A question mark indicates an unassigned or ambiguous mapping.
- Open **ZL → System dashboard** for time, local network status, GamePad battery, title counts, SD apps, [Aroma plugin status and controls](docs/plugins.md), play activity and staged Launchiine updates. **Storage and free space** checks available space on request. A slow drive can briefly pause this view. [Update and recovery instructions](docs/player-dashboard.md#update-a-test-installation) cover both files in a release.

## Install a test build

Use a Wii U that already boots a current Aroma setup, a writable SD card and a computer that can read the card for recovery. Use a 2024 or newer Aroma environment for its external storage and Quick Start support. The [Homebrew on Menu plugin](https://github.com/wiiu-env/homebrew_on_menu_plugin) supplies compatible `.wuhb` and `.rpx` apps from `sd:/wiiu/apps/`.

1. Check that your USB games appear in the original menu. Keep the drive attached and powered. Fully shut down the console before handling the SD card.
2. Match the approved commit to a successful [Build run](https://github.com/Victor-Villacis/launchiine/actions/workflows/build.yml). Download and extract **both** files from that run or use a verified matching beta package. **Keep `50d5f7d` disabled.** A profile switch and a subsequent startup froze on that revision. Review [recovery](docs/recovery.md) before testing an updated build.
3. Inspect the destinations below. Preserve any existing menu and helper on the computer first. If you find `men.rpx.launchiine-off`, `wiiu/launchiine/restore-men.txt` or `wiiu/launchiine/safe-mode.txt`, stop and check [recovery](#return-to-the-original-menu) before replacing anything.
4. Leave `sd:/wiiu/launchiine/` in place to retain your preferences and caches. Copy the helper first and the menu last. Compare both copies against the source files by SHA-256. If either differs, restore the previous pair or remove both test files before booting.
5. Safely eject the card, insert it in the console and start Aroma as usual. Launchiine should open in place of the original menu.

| Build artifact | File on the SD card |
| --- | --- |
| `men-rpx` | `sd:/wiiu/environments/aroma/men.rpx` |
| `launchiine-helper-plugin` | `sd:/wiiu/environments/aroma/plugins/launchiine_helper.wps` |

A packaged beta ZIP may already contain these paths under `wiiu/`. Check the contents first to avoid a nested `wiiu/wiiu/` folder. Keep the matching helper enabled for the original-menu shortcut.

### Check an optional offline library

A menu build can run by itself. These files have separate jobs and can be prepared on a computer. Add only the files you intend to change under `sd:/wiiu/launchiine/`.

| Files | First check |
| --- | --- |
| [`library-v1.tsv`](#offline-library) | Use **Library** for game tiles. For text search, the full offline catalog and the separate SD installer list, open **ZR → Console library**. Compare a known installed title in **Installed games & apps**, an indexed package in **SD installers** and a different edition in **All Games**. The installer list reflects the last export. |
| [`folders.txt` and `quick-settings.txt`](#fast-startup-and-shared-folders) | Check shared folders after the USB scan. Verify fast startup in **ZR → Menu preferences**. |
| [`gamedb8.txt` and `covers/*.lcv`](#covers-and-offline-use) | Select a game with known artwork and check the companion screen. A missing image can fall back to the icon. |

Only the live scan can supply an installed game to launch. Leave optional scene packs, folder imports and updater files aside until the first launch and return succeed.

### Start Launchiine by default

If the console already autoboots Aroma and opens the Wii U Menu, keep those defaults. The menu replacement loads whenever that environment requests the Wii U Menu, including normal startup and the usual return after closing a game. There is no Launchiine icon to install. Keep the prepared card in the console.

If the selectors still appear, use the [Aroma autoboot guide](https://wiiu.hacks.guide/aroma/autobooting.html). Choose **Aroma** as the environment and **Wii U Menu** in the [Aroma Boot Selector](https://github.com/wiiu-env/AutobootModule#usage). GamePad Quick Start can open a title directly. [Original Wii U Menu](#return-to-the-original-menu) deliberately changes the next menu start.

Each start scans the installed titles reported by the console. USB games can arrive after the first page. Games in folders remain in their folders. Installer packages, loose disc images, individual emulator ROMs, patches and DLC do not get their own game icons. Launchiine's larger grid applies only while it is running.

### Fast startup and shared folders

**ZR → Menu preferences → Fast startup (next boot)** skips the launcher fade, prioritizes visible icons and delays audio setup. Launchiine starts after the console logo. It cannot skip that part of boot. Keep the original boot target and recovery path.

For a **fresh shared layout**, unpack a verified menu and matching helper on the Mac. The optional step below validates an organizer export and stages two files in the local release tree. Leave out either flag to stage just the other one.

```sh
python3 -B tools/stage_layout.py "$HOME/Launchiine-stage" --folders "$HOME/Menu/folders.txt" --fast
```

This checks the file pair’s headers and the folder references. It does not verify the release source, install a beta, read the SD or create folder assignments. Use a local directory with no existing shared layout, recovery copies or grid order. Before any later transfer, check the destination separately. Preserve existing `folders.*`, `outsideFolders.*`, `grid-order.*` and `quick-settings.*` files. For an existing setup, use the menu preference and organize titles on the console. The optional fast seed uses Classic defaults. Personal settings retain their own values.

The same `folders.txt` applies to every Launchiine user. It matches live title IDs, so folders can fill in as USB discovery completes. It leaves Nintendo’s menu layout, games and saves alone. After a previous crash, test [quiet recovery](docs/recovery.md) and the plain menu first, then try the shared layout.

## First five minutes

1. Use console POWER for the first boot and choose your usual user. Press **ZL**. The heading counts games and demos, including how many are on USB. System apps, homebrew, updates and DLC are excluded. With a Wii Remote, press **B** on the main grid.
2. Open **Library and layout → USB status**. The loader scans immediately and checks again for up to three minutes. **Show latest scan** updates the displayed numbers. Late arrivals appear while you browse.
3. Find a known-working USB game. Press **X** to swap screens and check its cover. Launch the game and verify the user, sound and existing progress. At a safe point, try **HOME → Resume**. Save, wait for writing to finish, then use **HOME → Close Software**. Check that the launcher returns with the same user and selection.
4. Try **ZL → Themes** and **ZL → Original Wii U Menu**. Confirm Launchiine returns on the following menu start. Use the [full test plan](docs/usb-startup.md#console-checks-before-release) for cold starts, Wii-mode titles, larger libraries and recovery.

If a drive is missing, a format prompt appears or a save is unexpectedly absent, stop the trial. Decline formatting and leave storage attached. Record the user, title, error and USB status before [returning to the original menu](#return-to-the-original-menu). Keep the library unchanged until you have compared three cold starts.

## Controls

The table gives Wii U button names. The hint strip follows the last controller used. [See how the physical names map to actions](docs/player-dashboard.md#controller-center).

| Action | GamePad, Wii U Pro or Classic Controller | Wii Remote |
| --- | --- | --- |
| Open game folders | Right stick down or tap Library on the Classic home grid | On the TV grid, point at Library and press A |
| Select | D-pad, left stick or GamePad touch | D-pad, Nunchuk stick or TV pointer |
| Start game or open folder | A or tap the selected icon | A |
| Back, leave search or cancel | B or the folder back tab | B |
| Open Launchiine settings | ZL | B on the main grid |
| Quick menu | ZR outside search or ZL → Quick menu | B on the main grid → Quick menu |
| Previous or next page | L or R | − or + |
| Move a title, edit a folder or choose a controller profile | Y | 2 |
| Swap grid and companion | X or the GamePad corner button | 1 |
| Search or edit the current query | + or tap the search field | B on the grid → Quick menu → Console library → Installed games & apps → Search and filters → Enter search |
| Refine an active search | ZR or tap Refine | Point at Refine on the TV and press A |
| User picker | − or tap the Mii | B on the main grid → Users. Confirm a different user on the original Wii U Menu. |
| System HOME Menu | HOME | HOME |

**Returning to the menu.** Release held buttons and lift your finger when you return from HOME or reconnect a controller. HOME and SYNC take priority over menu actions. A Remote that disconnected or lost its pointer must select a tile again. If two players press buttons together, only one new action can reach the menu in that frame. On the software keyboard, Cancel wins over simultaneous OK.

Press **Right** from any last-column tile to enter the next page on the same row. On a short final page, use the closest available row. Press **Left** at the first column to cross back.

When a Wii Remote points at the TV while it shows the companion, pressing **A** brings the grid to the TV. Point at a tile and press **A** to select. Release and press **A** again on the same tile with the same Remote to open it. The explicit **Start** hint acts on the current selection. With no pointer, use the D-pad and **A**. In a dialog, point at the desired row. Use **Next** and **Previous** for long lists.

## Quick menu

Press **ZR** from the grid or a folder. During search, choose **ZR → Quick menu**. With a Wii Remote, press **B** on the main grid and choose **Quick menu**. The main settings still open with **ZL**.

| Quick menu in Midnight | Menu preferences in Retro 90s |
| --- | --- |
| ![Preview of favorites, recent launches and page jump commands](docs/themes/midnight-quick.png) | ![Preview of button hints, sound, animation and history controls](docs/themes/retro90s-quick.png) |

- **Favorites** holds up to 60 games, demos or homebrew apps. Highlight an icon and choose **Add to favorites**. To start a favorite, select it, check the title ID and storage location, then choose **Start**. A favorite is also a shortcut in Rows. It uses no extra grid slot and leaves the original icon in its folder.
- [Continue Playing](docs/continue-playing.md) lets you cycle available recent games with Left and Right. Choose **Start** explicitly. **Discover games** shows local picks and **Later arrivals** lists games discovered after the first scan.
- **Recent launches** lists the last 12 distinct launch requests made through Launchiine, newest first. A request can still fail after the system takes over. System apps are excluded.
- **Previous game** offers the most recent game or demo in the current library that is available and different from the highlighted title. Verify the title and storage, then choose **Start**. This row disappears when history is off or there is no other eligible game.
- **Missing** means a saved ID is absent from the current scan. Wait for the USB drive and choose **Check again**. A favorite can also be removed here. Removing it leaves installed files and saves alone.
- **Jump to page** shows the current page and the first icon on each destination page. Longer grids are grouped into ranges of six pages. For an instant jump, tap a dot at the top of the grid or point at it on the TV and press **A**. Both methods select the first icon on the page without starting it.
- **Console library** opens the [offline library](#offline-library). During a grid search it keeps the current query. The **+** shortcut on the GamePad still opens the original grid keyboard.

### Menu preferences

Open **Quick menu → Menu preferences**. Settings belong to the selected shared or personal library. Fast startup takes effect when the menu next starts.

| Setting | Behavior |
| --- | --- |
| Button hints | **Auto** shows shortcuts for about four seconds after input at 60 fps. Press again in preferences to cycle through **Always**, **Off** and **Auto**. The row follows the active grid and the last controller. Tap a visible action on the GamePad or point and press A on the TV. Tapping **Pages** opens the page chooser. |
| Menu music and Sound effects | Toggle the background loop and launcher feedback independently. A repeat skips the duplicate sound until that effect has fully stopped, including while it is queued. The input still works. Both default to on and affect only Launchiine. Starting with both off skips audio initialization. Turning either back on loads it on demand. |
| Fast startup (next boot) | Optional. Skip the initial grid fade, prioritize visible game icons and start enabled audio after the grid appears. The optional homebrew splash also follows this preference. |
| Grid animation | Turn off to snap between pages, switch folder colors instantly and stop background particles and plaza motion. This also skips the optional homebrew splash and its two image reads. Installed games already go straight to their launch checks. Theme previews and system animations are unchanged. |
| Recent launches | **Clear recent launches** empties the list. Turning it off clears the list and stops recording new entries. Both ask for confirmation. Last selection for startup, system activity and favorites remain separate. |

The hint row yields to folders, searches, dialogs, update notices and messages. If it has faded, move the selection or tap unused space to bring it back. Physical shortcuts work with hints off. Settings and favorites stay in `quick-settings.txt`. If a save fails, check free space and card access. A malformed or newer settings file is left untouched. Move it aside with the console powered off to try the defaults.

## Find a game

Press **+**, type `MK8` and confirm to find *Mario Kart 8*. Use **+** again to edit the existing text. Cancel keeps the current results. To browse without typing, open **ZL → Library and layout → Browse by platform**.

| Midnight · ranked results | Retro 90s · no matches |
| --- | --- |
| ![Search with a Wii U filter, the current result count and controls](docs/screenshots/search-results.png) | ![No results with a suggestion to change the filter](docs/screenshots/search-empty.png) |

These GamePad captures come from Cemu with numbered test titles. The search strip follows the grid when you swap screens. Tap its magnifier to edit, sliders to refine or circled X to clear. The counter shows your position and the total number of hits.

- **Search across folders.** Enter a short or long title, three to eight consecutive initials, a four-character product code or a 16-digit title ID. Search ignores case, punctuation and common Latin accents. Exact names and prefixes rank above partial matches. The best match stays first as names arrive. Once you move, your selection follows the title.
- **ZR → Filter by platform or storage** keeps your words and replaces the current filter. Try `@usb mario`, `@vc` or `@homebrew`. Use one [leading filter](docs/player-dashboard.md#libraries-and-layouts) at a time. Choose **All platforms and storage** to remove it.
- **ZR → Sort** offers **Best match**, **Name A-Z**, **Favorites first** and **Recent first** when history is on. Sorting lasts until you clear the search. Your folders and saved icon positions stay in place.
- **ZR → Pin search at startup** saves one query of up to 64 UTF-8 bytes in the current library. In shared mode everyone using that library sees it. The pin stores the filter and words in plain text. It does not save the sort order. To remove it, reopen the same search via **Quick menu → Pinned search** and choose **ZR → Unpin startup search**.
- **B** or **Clear** leaves the search and keeps any pin. If a USB game is missing, allow time for discovery. For zero results, try a shorter name or change the filter.

## Offline library

Open **ZR → Console library**. With a Wii Remote use **B → Quick menu → Console library**. Choose where to look, then choose **Search and filters → Enter search**. You can also open **Console library** from an active grid search to carry your words across.

| Collection | What it includes |
| --- | --- |
| Installed games & apps | Games and homebrew in the current scan, including those inside folders. Storage and favorites come from the launcher. Use the main grid for system apps. |
| SD installers | Packages in the last installer inventory, including separate updates. Select **Check SD package** or **Check update package** to compare the selected folder’s metadata ID. **Package location** shows the inventory path over as many pages as needed. A match does not establish completeness or playability. |
| All Games | Indexed Wii U, Wii and GameCube editions plus unmatched installed titles and inventory entries. Different regions can produce several results for one game. |

**Emulator library** opens a separate browser with the current search text. It combines recognized installed Virtual Console games, supported files found in [native emulator folders](docs/emulators.md) and an optional local game index. Opening this browser scans those folders in the background. Back cancels the directory walk. Filter by platform or collection, select a game and open **Game information** for artwork and file status. The Classic grid keeps its icon order.

**SD installers**, **All Games** and the wishlist require an optional [offline index built on a computer](docs/library-builder.md). The file belongs at `sd:/wiiu/launchiine/library-v1.tsv`. Search uses the strongest match across alternate names, so an exact match in a later translation outranks a partial match in the first one. It is read on first use, so it adds no startup scan. If the file is damaged or absent, **Installed games & apps** remains available. In recovery mode the original keyboard opens directly.

- Try a name, initials, product code or 16-digit title ID. Regional names can match the same edition. If there are no direct hits, the browser tries a single spelling correction and labels approximate matches.
- Choose **Filter results** for platform, genre, minimum local players, release year or publisher. Filters combine. Unknown metadata will not satisfy a selected filter. **Clear search and filters** starts over.
- Turn pages with left and right or **Previous** and **Next**. **Jump to results** narrows a large list by ranges. Select **Game information** for IDs, available aliases and **View cover**. The preview uses cached artwork first and may request one cover from GameTDB. Searching itself works offline.
- **Start** requires a live title and follows the normal launch checks. **Show on grid** can leave a filter and open a folder. If a USB drive appears late, choose **Refresh installed titles** to pick up new results from the launcher scan. This does not recompile the installer list.
- **Add to wishlist** bookmarks a specific edition without installing it. The shared library and each personal library have their own `wishlist.txt` with room for 1,024 entries. Missing editions stay bookmarked across refreshes. Removing a wish leaves favorites and games alone.

The browser never installs, deletes or modifies game packages. Rebuild the index on your computer when the catalog or installer inventory changes. Keep personalized indexes private.

## Organize and launch games

- **Folders** include System and Homebrew. Press Y on a title to move it or create a folder. Press Y on a folder to change its color or manage a custom folder. Deleting a custom folder returns its games to the main grid. [Folder example](docs/screenshots/folder.png)
- **Position an icon** outside search with **ZL → Library and layout → Arrange icons → Move selected icon**. Choose a page and position. Other icons shift to make room. If the library changes during the move, choose again. **Reset order here** clears that view's saved positions, including temporarily absent titles.
- **Group games by storage** in **Arrange icons** creates USB and console groups for known locations. Manual moves take precedence. Turning groups off keeps those moves. Icon positions and storage grouping apply to all users on this card.
- **Wii and GameCube injects** appear as installed Wii U titles. Wii-mode titles can offer TV only, TV and GamePad, or GamePad screen only. Using the GamePad as a controller also requires support reported by the title. The last choice is remembered per game. The launcher rechecks the title before applying it. This feature does not load loose Wii or GameCube disc images.
- **Launch errors** detected before handoff offer a retry and relevant storage or menu options. If the system rejects a title after handoff, compare it in the original menu under the same user and record the exact error.

## Themes, users and system tools

**ZL → Themes** marks the active theme. Preview the grid in Light, Dark, Midnight or Retro 90s. The illustrated themes also offer **Preview game details**. Choose **Apply and restart menu** to save and reload both screens. Back cancels. Artwork is embedded in the menu. You can switch back at any time.

**ZL → Themes → Typeface** changes text on both screens for all users after a menu restart. **Automatic** keeps your existing SD font if usable and falls back to **Classic**, the original rounded font. **Atkinson Hyperlegible** has distinct letter and number shapes. Try it from your normal TV viewing distance. For names in scripts the bundled fonts lack, choose Automatic with a compatible custom font. Recovery uses Classic and ignores the startup search for that session.

| ZL menu | What it does |
| --- | --- |
| Library and layout → Game updates | Compares separate installed patch versions with Nintendo's regional version list. Look for the source and age of the list. **Check now** bypasses the six-hour cache. **Review games** compares versions. An offline or incomplete list can miss updates. Use the original menu for installation. |
| System apps | Shows shortcuts for detected system software, controller pairing and applets such as Download Management. Some entries guide you through the original menu. See [Wii U features](#wii-u-features-and-game-switching). |
| Users | Shows the current and default users. Pick the current user to continue. For another user, confirm **Open Wii U Menu**, then use **Switch User** there. This requires the matching helper. Nintendo handles account changes, creation and defaults. [Details and recovery](docs/recovery.md#changing-users). |
| Original Wii U Menu | Requests a one-time return using the matching helper. See [recovery](#return-to-the-original-menu). |

## Wii U features and game switching

**ZL → System apps** shows shortcuts for your console region. Select **Next** to see the rest. If a system title is missing, wait for the library scan and reopen the list. An app appearing here does not guarantee its online service is available.

| What you want | Where to go |
| --- | --- |
| Edit or create a regular Mii | Choose **Mii Maker** when detected. Launchiine’s top-left Mii opens the user picker. |
| Change a user’s own Mii | Choose **Edit user Mii** and open the original menu once. Select the user at top left, then **Change Mii → OK → Edit User Mii**. [Nintendo's Mii guide](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1092) |
| See the moving Miis | Choose **WaraWara Plaza**. The plaza is part of Nintendo’s original menu. **X** swaps the plaza and grid there. Launchiine also offers a separate [local plaza](docs/plaza.md) with the active profile portrait when available. [Nintendo's screen guide](https://en-americas-support.nintendo.com/app/answers/detail/a_id/15800/) |
| Open Wii channels | Choose **Wii Menu and channels**, then **Wii Menu** in the original menu. Have a synced Wii Remote ready. In regular Wii mode the GamePad can show the picture. Use Wii controllers for input. [Nintendo's Wii Menu guide](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1271) |
| Use a physical disc | Choose **Game discs**, then use the original menu’s disc icon. Wii discs require Wii mode. |
| Manage the console | Use **System Settings**, **Daily Log**, **Parental Controls** or **Notifications** when detected. Check parental restrictions separately on the console. |

The guides for Wii channels, the profile Mii, the plaza and discs default to **Cancel**. Choose **Open original Wii U Menu once** to use the [matched helper](#return-to-the-original-menu). Launchiine returns on a subsequent normal menu start. These commands leave the installed titles and saves in place. The original menu still has its own icon limit.

These two Cemu captures show the same selection on both screens in a 315-title test library.

| TV · library | GamePad · details |
| --- | --- |
| ![Fixture 300 selected in the TV grid](docs/screenshots/tv-covers.png) | ![Fixture 300 artwork and details on the GamePad](docs/screenshots/pad-details.png) |

**Switching screens.** Press **X**, **1** on a Wii Remote or the GamePad corner button. The same grid moves between displays, preserving focus, folders, filters and loaded posters. Rapid swaps are combined into a single preference change after 45 menu frames or when leaving. During a game use its own [Off-TV Play support](https://www.nintendo.com/en-gb/News/2013/February/Spotlight-on-Wii-U-Off-TV-Play-728535.html). For optional mirroring, [SwipSwapMe](https://github.com/wiiu-env/SwipSwapMe#usage) is a separate Aroma plugin that forces stereo when enabled. Check its configured shortcuts before use.

**Switching games.** For the same game, use [HOME and Resume](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1539) where available. For a different game, save first, close the current software through HOME, then choose **ZR → Previous game → Start** or **ZR → Recent launches** in Launchiine. If a pinned search is active choose **ZR → Quick menu** first. A launch starts a fresh session. The launcher cannot preserve the running state of multiple games or shorten the console's own close sequence.

**If a switch is interrupted.** Returning during a homebrew splash cancels the pending start. Choose the app again. Both screens hide the previous library during an account check. If you see **Check Wii U user**, use **Retry user check** or **Original Wii U Menu**. Switch users in Nintendo’s menu. If an already stopped launcher regains control, it offers **Keep waiting** and **Restart menu**. A restart requests a fresh menu without retrying the game. See [recovery and trace events](docs/recovery.md).

**Starting from power off.** If [GamePad Quick Start](https://www.nintendo.com/en-gb/Support/Legacy-system/Quick-Start-screen-890388.html) is already enabled, GamePad power can start a recent game directly. Use the console power button when you want the launcher. [Aroma AutobootModule](https://github.com/wiiu-env/AutobootModule#usage) supports the GamePad Quick Start screen.

**Orange power light.** The [standby indicator](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1336/~/standby-functions-overview) means the powered-off console is doing background work and can still power USB storage. Leave the drive connected. Save before closing software or powering off. Only **HOME → Resume** can continue a suspended, still-open game where supported.

## Covers and offline use

Launchiine reads cached details first. The GameTDB worker prioritizes the selected cover, then the current and adjacent pages. It keeps up to 48 decoded covers in memory. Missing artwork falls back to the title icon. Name matching for injects can be approximate. [Game details example](docs/screenshots/tv-info.png)

**ZL → Library and layout → Refresh GameTDB** retries missing matches and artwork. The fraction counts metadata matches among titles ready for lookup. Cover loading can continue after the lookup finishes. Confirmed misses are normally retried after a week.

If the artwork server is unreachable twice in a row, the launcher pauses cover requests for a minute. Disk covers, icons and metadata lookups still work. Revisit the page after the pause or use **Refresh GameTDB** to retry immediately. Connection failures never enter the week-long missing-cover file.

To preload a compatible cache, place `gamedb8.txt` and the `covers/` directory directly under `sd:/wiiu/launchiine/`. Keep the original filenames and the `LCV1` format. Ordinary JPEG or PNG files cannot be renamed to `.lcv`. Optional local [Wii U](https://www.gametdb.com/wiiutdb.zip?LANG=EN) and [Wii/GameCube](https://www.gametdb.com/wiitdb.zip?LANG=EN&FALLBACK=TRUE&WIIWARE=TRUE&GAMECUBE=TRUE) catalog ZIPs supply metadata only. Local archives take priority even during refresh. Replace a stale or damaged archive before trying again.

**Network behavior.** Missing data can trigger HTTP requests to GameTDB, including cover IDs. The separate patch checker contacts Nintendo's version service. Preloading artwork alone does not disable networking. Diagnostics add no analytics service. The normal logger may broadcast diagnostic messages on the local network.

## Read the diagnostics

Open **ZL → Library and layout → Diagnostics**. Each view is a snapshot. Choose **Refresh snapshot** to update the numbers without requesting another download or drive scan.

| View | How to read it |
| --- | --- |
| Recent frames | Mean, peak and count above 20 ms for the last 300 rendered frames or fewer during startup. Measures work before the VSync wait. Compare scrolling with an idle grid. This measurement excludes the VSync wait and cannot establish display FPS. |
| Frame pacing and icons | Average render-loop FPS across up to 300 frame-start intervals, including VSync and post-frame work. The window restarts on foreground release. Inspect P95 and peak intervals for stalls, then compare uploaded and deferred icon counts. This measures the menu loop, not display refresh or in-game FPS. |
| Frame timing and CPU | Shows the core count, active render core and the number of frames above 16.67 ms. P95 and P99 are the times within which 95% and 99% of the sample finished. A high P99 with a low mean can indicate short stalls. |
| Cover activity | RAM hits count ready cover requests. SD hits and downloads count successful cover loads, including prefetch. The same image can contribute to several counters. Requests include catalog and artwork transfers. Errors can include connection, parsing, decoding and write failures. Expected missing-cover HTTP 404s are excluded. Counters restart with the menu. |
| USB status | Shows the device or mount reported by the system, successful queries, the most recent query duration and time to the first USB game. A failed query shows the stage that failed. The latest count can fall below the distinct titles seen so far. A listed device alone does not confirm readable games. |

The log records the first frame, interactive grid, first successful scan and first applied details batch separately, in milliseconds since menu startup. On foreground return the log measures the first redrawn frame from reacquiring the foreground, excluding the time in another application. See [menu and game lifecycle checks](docs/cemu.md#measure-frame-pacing-and-foreground-returns) for the difference between an applet return, a new menu process and a hardware power cycle. Later USB batches can still add games. **Details ready** reports the number of textures created and their input bytes. A successful scan alone can precede the artwork by many frames.

You can select a USB game while other icons are loading. Launchiine waits up to 2.5 seconds for the background reader to pause before it checks the selected title. If **System busy** appears, wait for the grid to settle and retry. Pressing HOME during the wait cancels the request. Returning to the menu will not launch it automatically. See [USB startup and launch checks](docs/usb-startup.md).

If **USB media error** appears, pause the test and follow the [USB recovery steps](docs/recovery.md#repeated-usb-disconnection). For the rest of the session, the launcher skips background USB name and icon reads and the dashboard skips the USB space check. Cached icons may remain visible.

If titles are missing, compare the final scan with the original menu. The first record for each title ID stays on the grid for the session. An icon can remain visible after the drive stops responding. If a title scan fails, or no longer lists a USB title at the same path, the worker skips new name and icon reads for that entry until a later successful scan confirms the original path. This cannot interrupt a read already in progress. Cached files cannot create installed titles. The loader reads the system’s list of titles from already connected drives. It cannot mount a drive or handle hot removal. Power off before checking cables. **Never format a drive containing your library.**

## Return to the original menu

After two incomplete starts, Launchiine opens a quiet recovery prompt. **Continue with active user** starts library discovery in Classic view. **B** stays at the prompt. **Original Wii U Menu** requests a one-time return without starting Launchiine’s game scan. The Wii U and its other services still have access to connected storage. A [manual safe-mode marker](docs/recovery.md) can request that same screen before preferences load. A valid previous quick-settings revision can recover an interrupted save. A damaged primary is kept read-only.

**For one start**, choose **ZL → Original Wii U Menu**. Launchiine saves a marker and temporarily renames its own menu to `men.rpx.launchiine-off`. The helper puts it back after the original menu starts.

**Wii Menu** is the separate Wii environment. Use **ZL → System apps → Wii Menu and channels** for the guide and have a Wii Remote available. If the original-menu shortcut reports a missing helper, duplicate menus or a pending restore, resolve that first with the console fully powered off. Avoid removing a marker or menu just to clear an error.

For an older version, [prepare a matched rollback pair offline](docs/rollback.md) on the computer from a known working ZIP and its trusted SHA-256. The tool writes a receipt after both files pass verification.

**For rollback**, fully power off first. On the computer, move the test `men.rpx` and `launchiine_helper.wps` out of the active Aroma directories. Restore any previous versions you saved. Leave games, saves and the USB drive alone.

**If a handoff was interrupted**, preserve `restore-men.txt` and both menu filenames before changing anything. If both files exist, do not overwrite either. Check the active environment and the helper version. The helper leaves the marker in place when it cannot safely restore the file. For a manual recovery, keep the helper disabled while you resolve the marker and restore the known-good setup. [Recovery checks](docs/usb-startup.md#console-checks-before-release)

## Preferences and optional files

All paths in this table are relative to `sd:/wiiu/launchiine/`. Keep personal settings separate from rebuildable caches.

| Purpose | Files |
| --- | --- |
| Preferences | `quick-settings.txt`, `profiles/<persistent-id>/quick-settings.txt`, `folders.txt`, `grid-order.txt`, `theme.txt`, `typeface.txt`, `screens.txt`, `wiidisplay.txt`, `lastTitle.txt` |
| Recovery and session state | `startup-1.pending`, `startup-2.pending`, `update/`, `restore-men.txt`, `accountChosen.txt`, `safe-mode.txt`, optional `diagnostics.txt` and `boot-trace.txt`, and any `.tmp` or `.prev` theme, typeface, quick-settings or grid-order files left during a save |
| Rebuildable data | `names.txt`, `icons.bin`, `updates.txt`, `gamedb8.txt`, `covers/*.lcv`, `covers/missing.txt` |
| Optional search index | [`library-v1.tsv`](docs/library-builder.md), built from local catalog and inventory snapshots |
| Optional emulator library | [`emulator-v1.tsv`, `emulator-art/*.lcv`](docs/emulators.md), read on demand |
| Controller and emulator preferences | `game-profiles.tsv` in the shared or personal folder. Preserve `.prev` during recovery. |
| Wishlist | `wishlist.txt` in the shared or personal folder. Preserve `wishlist.prev` if recovery is needed. |
| Optional artwork and details catalogs | `wiiutdb.zip`, `wiitdb.zip` |
| Custom font in Automatic | `font.ttf`, `font.otf` or `font.ttc`, checked in that order. Use a font up to 32 MiB with Latin letters, digits and the characters in your game names. Invalid fonts fall back to the built-in font. |
| Menu music | `music.ogg`, `music.mp3` or `music.wav`, up to 5 MiB |
| Sound effects | Files under `sounds/` named `select`, `page`, `open`, `folder`, `back`, `launch`, `menu` or `error`, up to 2 MiB each. Prefer MP3 or Ogg. WAV and very short clips may play only once. |

The built-in music keeps its original file, pitch and 15.74-second period. On each repeat, Launchiine eases from the final sample into the first 3 ms of the loop during playback. The first play and custom music files skip this treatment. See [how to verify the loop in Cemu](docs/cemu.md#verify-music-loops).

## Build and test

Run from the repository root with Docker. These commands build the paired menu and plugin using the pinned toolchains. Use a clean checkout or run `make clean` in the corresponding container when changing compiler flags.

```sh
docker build -t launchiine-menu .
docker run --rm -v "$PWD:/project" launchiine-menu make
docker build -t launchiine-helper helper_plugin
docker run --rm -v "$PWD/helper_plugin:/project" launchiine-helper make
```

Outputs are `men.rpx` and `helper_plugin/launchiine_helper.wps`. The normal build uses checked-in PNGs. See [theme development](docs/architecture.md#theme-artwork-and-switching) for regenerating them.

Host checks use Bash, Python 3.9 or newer, a C++17 compiler with sanitizers and zlib headers. The artwork suite also needs libgd development files. Run the threaded suite separately on a host supporting ThreadSanitizer.

```sh
CXX=clang++ tests/run.sh
CXX=clang++ tests/run.sh threaded
CXX=clang++ tests/run.sh covers
CXX=clang++ tests/run.sh player_tools "$PWD/men.rpx" "$PWD/helper_plugin/launchiine_helper.wps"
python3 -B tests/test_prepare_update.py
python3 -B tests/test_prepare_rollback.py
python3 -B tests/test_cemu.py
python3 -B tests/test_build_library.py
python3 -B tests/test_build_emulators.py
python3 -B tests/test_verify_library.py
```

Use `CXX=clang++ tests/run.sh scaling` for [library benchmarks and tradeoffs](docs/performance.md). Compare the ordering checksums before interpreting timings.

Run the [999-title menu stress test](docs/cemu.md#stress-the-live-menu) to exercise screen swaps, dialogs, search and cover churn with synthetic input. Its separate executable is for Cemu only. The [regression checklist](docs/architecture.md#stress-and-regression-checks) maps each failure to a repeatable check.

The [Cemu USB simulation](docs/cemu.md#simulate-usb-discovery) replays a late external library, duplicate titles, a missing scan and recovery in the actual menu. The [offline library workload](docs/cemu.md#offline-library-workload) exercises a private index with synthetic installed games. Simulator builds stay separate from the installable menu. The [ordinary Cemu test](docs/cemu.md) runs the built RPX against 317 numbered entries and checks discovery and cached icons. Add [`--audio both`](docs/cemu.md#exercise-the-audio-callback) to check the mixer with host output muted. Use the [test plan](docs/usb-startup.md) for individual suites, private library replays and console checks. [Roadmap](ROADMAP.md) tracks remaining work.

## Report a problem

Include the build commit, firmware and Aroma version, exact steps, controller, grid screen, hint mode, selected theme and typeface, first and final USB counts, and whether the same game works in the original menu. A photo of the diagnostics screen helps. For a freeze, include the last log lines if available.

For freezes, the optional [SD startup trace](docs/recovery.md#optional-startup-trace) records a short list of stages without account or game identifiers. It is off by default. The last stage can narrow down a hang without identifying its cause.

The launcher tries the Aroma logging module first. Its fallback can send UDP logs on port 4405. On macOS, use `nc -klu 4405` on the same trusted network and press Control-C to stop. A clean build with `make VERBOSE=1` adds per-title details and a render heartbeat. Redact account, title and device information before sharing logs. Keep private console dumps, exports and caches out of issues and pull requests.

## Credits and license

Based on [Maschell's original Launchiine](https://github.com/wiiu-env/launchiine) and the [community continuation by vbarros22](https://github.com/vbarros22/launchiine), which credits Claude for implementation assistance and its testers for hardware feedback. Thanks to Dimok for the GUI foundations, the Aroma and libgui contributors, and [GameTDB](https://www.gametdb.com/) for metadata and covers.

The original vector art for Midnight and Retro 90s takes inspiration from the LaunchBox community's [Pulse](https://forums.launchbox-app.com/files/file/2978-pulse/) and [New Retro Big Box](https://forums.launchbox-app.com/files/file/224-new-retro-big-box/). The [Atkinson Hyperlegible font](licenses/Atkinson-Hyperlegible.md) by Braille Institute of America is bundled under the SIL Open Font License 1.1. See the [GNU General Public License](LICENSE) and individual source notices.
