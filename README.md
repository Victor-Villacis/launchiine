## Launchiine (community continuation, v0.4 beta)

A Wii U Menu replacement for [Aroma](https://aroma.foryour.cafe/), based on [launchiine by Maschell](https://github.com/wiiu-env/launchiine).
This branch builds on the community continuation by vbarros22, who directed the upstream work with Claude by Anthropic.

> **Unreleased test branch.** The [upstream v0.4 beta](https://github.com/vbarros22/launchiine) was tested on hardware. This fork's USB, picker, catalog and launch changes have passed host tests and still need physical console testing. Read the [test and recovery plan](docs/usb-startup.md) before a trial.

### Choose your theme

Open **ZL → Themes**. On a Wii Remote, press **B** on the main grid. The active theme is marked. Choose **Light**, **Dark**, **Midnight** or **Retro 90s** to preview the grid. The two illustrated themes also offer **Preview game details**. Back returns to the picker without saving. **Apply and restart menu** saves the selection and reloads Launchiine on both screens. You can switch back the same way.

| Midnight | Retro 90s |
| --- | --- |
| ![Midnight sample grid](docs/themes/midnight.png) | ![Retro 90s sample grid](docs/themes/retro90s.png) |
| ![Midnight sample details](docs/themes/midnight-details.png) | ![Retro 90s sample details](docs/themes/retro90s-details.png) |
| An aurora over a mountain lake with cyan highlights and glass tiles. | A sunset skyline, neon grid, striped panels and yellow selection brackets. |

These are design previews with original sample icons and a fictional game. Your installed icons and covers remain in use. The artwork ships inside `men.rpx`. Switching needs no downloads or extra theme files and affects Launchiine only.

The designs take inspiration from the LaunchBox community's [Pulse](https://forums.launchbox-app.com/files/file/2978-pulse/) and [New Retro Big Box](https://forums.launchbox-app.com/files/file/224-new-retro-big-box/). All new artwork is drawn from [original vector sources](tools/themes).

### What's new in this branch

- **See where a game lives.** The information panel shows USB, Console or SD when known. Open ZL for the current game and USB counts. Games and demos count toward this total. System apps, Aroma homebrew, updates and DLC are excluded.
- **Find a game from anywhere.** Press + to search across folders by short or long name, four-character product code or a full 16-digit title ID. The search bar shows your position and the number of matches. Press B to return to the previous view.
- **Catch late USB titles.** New arrivals get their own metadata pass. Installed updates from later scans also refresh the badges. The grid keeps the selected title in view as search results change.
- **Refresh details.** **ZL → Library and layout** shows the GameTDB match count. Choose **Refresh GameTDB** to recheck the current library and retry missing covers. Covers load on demand as you browse. A match counts a catalog entry even when no cover exists.
- **Recover from launch errors.** A failed title lookup or homebrew check leaves browsing and background loading available. A failed user switch lets you choose again. The original menu helper preserves a pending restore if the rename fails.

### Using the new ZL menu

The Wii Remote opens the same menu with **B** on the main grid. In long dialogs, use **Next** and **Previous** with a controller, touch or pointer. Back cancels the current step.

| Goal | What to do |
| --- | --- |
| Move a game or folder | Highlight it outside search. Open **Library and layout → Arrange icons → Move selected icon**. Choose a page if needed, then a position. Other icons shift. If the list changes while you choose, try again. |
| Group by storage | Turn on **Group games by storage** under **Arrange icons**. USB and console games with known locations get folders. Manual moves take priority. New games follow saved positions in alphabetical order. Search still crosses folders. |
| Undo a layout | **Reset order here** clears the saved order of the current folder or main grid, including absent titles. It preserves folder membership. **Turn off storage groups** is separate. |
| Check the drive | **Library and layout → USB status → Show latest scan** reads the latest background result. A device can appear before its mount path or games. A listed mount cannot guarantee that a specific game is readable. |
| Check game patches | **Game updates → Check now** refreshes the version list. Choose **Show results** while a check is running. **Review games** shows each possible update and compares patch versions. A late scan can change the result. |
| Open a system app | **System apps** links to System Settings, the system controller pairing screen and supported regional applets detected on the console. Network services may be unavailable. |
| Manage users | **Users** shows the current and default users. Switch an existing user here. **Add a user** and **Change default user** explain the next step and offer a handoff to the original menu. |

**Launch retries.** Wii Virtual Console and Wii-mode GameCube injects use the same launch decision for the display question and system request. Only titles reporting GamePad controller support get that option. If the storage record changes or the launcher cannot read reliable metadata, retry from the error dialog. It includes the title ID and storage when known. An OS error after handoff is outside this check. This change cannot repair accounts, licenses, missing content or broken injects.

**Updates and users.** An online version list can be reused for six hours. A failed check is labeled even if a previous list is available. “No patch seen” means the scan has not reported a separate update for that game. An empty result only covers the titles discovered and matched so far. For a game you want to update, open the **Original Wii U Menu** and start that game online if it is visible there. The system handles any offered update. **Download Management** opens the system queue. It does not enqueue the selected game. An icon outside the original menu's capacity may be inaccessible there. The launcher never installs content, creates a profile or writes the console's default user.

Nintendo provides [an example of the game update flow](https://en-americas-support.nintendo.com/app/answers/detail/a_id/10625/~/how-to-update-mario-kart-8), [local user setup](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1716/p/603) and [default user settings](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1093/p/603/c/737).

### Upstream screenshots
| | |
|:---:|:---:|
| ![Icon grid, light theme](docs/screenshots/grid-light.png)<br>Icon grid on the GamePad (light theme) | ![Icon grid, dark theme](docs/screenshots/grid-dark.png)<br>Dark theme, grid on the TV |
| ![Game info with cover](docs/screenshots/tv-info.png)<br>Game info and cover from GameTDB | ![Wii Remote pointer](docs/screenshots/tv-grid-pointer.png)<br>Grid on the TV with the Wii Remote pointer |
| ![Folder](docs/screenshots/folder.png)<br>Folder with its bar, back tab and wrench | ![Search](docs/screenshots/search.png)<br>Search results with the searched words |
| ![ZL menu](docs/screenshots/menu.png)<br>ZL menu: System Settings, original Wii U Menu, theme | ![GameCube inject](docs/screenshots/inject-info.png)<br>Wii / GameCube injects get covers too |

### What changed compared to the original
**Tries to look like the Wii U Menu** (all graphics are new drawings, no Nintendo files are included)
- **Alphabetical order** by full name, system apps first.
- **Four built-in themes.** The [theme picker](#choose-your-theme) previews each look and remembers the selection in `theme.txt`.
- **Every controller:** GamePad (buttons and touch), Wii U Pro Controller, Classic Controller and Wii Remote (with or without Nunchuk, pointer on the TV) – they control the grid wherever it is. The keyboard (search, folder names) works with them too. See [Controls](#controls).
- **Startup cache.** Names and icons are cached on the SD card. Late USB titles appear as the system reports them.
- Folders with a grid icon and their name, a colored background inside, name bar, folder settings (wrench) and back tab.
- **Folders:** fixed *System* and *Homebrew* folders plus your own folders (create, move titles, rename, delete, change color).
- **Game update notice:** titles with a newer update on Nintendo's servers get an orange badge and *Update available*.
- **Games start with their own intro** (boot image and sound), like in the Wii U Menu.
- Glass tiles, cyan selection with a *Start* band, name bubble over the selected icon; dialogs with a white panel, dark header and glossy buttons.
- **Homebrew:** `.rpx` / `.wuhb` apps from `sd:/wiiu/apps` show up and start like in the original menu
  (needs the [homebrew_on_menu](https://github.com/wiiu-env/homebrew_on_menu_plugin) plugin, included in Aroma).
- **Menu sounds** (own ones, each replaceable) and your own background music – see [Music and sounds](#music-and-sounds).
- Names follow the console language.
- **Search** (+ button): matches words in the short and the full name, ignores case, accents and punctuation,
  also finds titles inside folders. A bar at the bottom shows the searched words, B or the back tab leaves the search.
- **Stability:** fixed the random freezes and crashes (threading in the icon loader, GPU commands sent from a second thread,
  GUI objects deleted on another thread, file reads overwriting neighbouring memory, a hang on exit).
- **Switch screens** (X or the button top right), like the Wii U Menu: the icon grid on the TV and the game info
  on the GamePad, for playing with a Pro Controller or Wii Remote. The choice is remembered.
- The menu opens on the last started title (inside its folder if needed).
- The TV is rendered at the console resolution (1080p when set).
- The user's Mii in the top left corner: tap it or press - to switch users; without a default account launchiine asks at boot.
- **TV view:** the selected game's cover, publisher, year, genre, players and official description
  from [GameTDB](https://www.gametdb.com) (console language, English where there is no translation).
  Downloaded once and kept on the SD card.
  Homebrew, system apps and games without a cover show their icon.
- **Wii and GameCube games:** Wii and GameCube injects get high quality covers and info from GameTDB, found by their name.
- **Your own font:** a `font.ttf` on the SD card replaces the built-in font – see [Your own font](#your-own-font).
- ZL includes the **original Wii U Menu** and theme selection.
  The original menu needs the included `launchiine_helper.wps` plugin (in `wiiu/environments/aroma/plugins/`):
  launchiine steps aside for one start of the menu and the plugin brings it back right after,
  so the next time the menu starts it is launchiine again.

### Installation
1. For this branch, use the paired menu and helper artifacts from the same successful Build run. The upstream Releases page contains earlier code.
2. Extract `launchiine-<version>.zip` to the root of the SD card, or copy `men.rpx` to `sd:/wiiu/environments/aroma/men.rpx`
   and `launchiine_helper.wps` to `sd:/wiiu/environments/aroma/plugins/`.
3. Start the console as usual; launchiine shows up instead of the Wii U Menu.

Use a 2024 or newer Aroma: the GamePad's Quick Start Menu and external storage are handled by Aroma's
[AutobootModule](https://github.com/wiiu-env/AutobootModule), and older versions had problems with the Quick Start Menu.

Development builds of every commit are available as the `men-rpx` artifact in the Actions tab.

To go back to the original menu, delete (or rename) `men.rpx`.

### Upstream hardware testing
- Wii U with the latest system update, latest Aroma (November 2026), games on internal memory and USB.
- Up to three user accounts, and by testers with more than 300 titles.
- Works together with [Pretendo Network](https://pretendo.network) / Inkay.

### Controls
There are no button hints on screen, like in the Wii U Menu – only the switch button shows its button (X, or 1 when a Wii Remote was used last).

| GamePad / Pro Controller / Classic Controller | Wii Remote | Action |
|---|---|---|
| D-pad / left stick / touch | D-pad / Nunchuk stick / pointer | Select |
| A (or tap the selected icon) | A | Start the title / open the folder |
| B (or the back tab) | B | Leave the folder or the search / close a dialog |
| Y | 2 | Move the selected title (to a folder, the main grid or a new folder); on a folder: folder settings |
| X (or the button top right) | 1 | Switch screens: icon grid on the TV, game info on the GamePad (remembered) |
| L / R | - / + | Previous / next page |
| + | – | Search (empty search shows everything again) |
| - (or tap the Mii) | – | Choose the user |
| ZL | B (on the main grid) | Library and layout, game updates, system apps, users, original Wii U Menu and Themes |
| HOME | HOME | Wii U HOME Menu (from the system, e.g. to pair controllers) |

**Pairing new controllers** (Wii Remote, Pro Controller) is available through **ZL → System apps → Pair controllers**. You can also press HOME to open the Wii U HOME Menu, choose *Controller Settings* → *Pair* and press the SYNC button on the controller, like on the original menu. Launchiine has no pairing screen of its own.

Wii games (Wii Virtual Console and injects) ask for the display option before they start, like in the Wii U Menu: GamePad as a controller, TV only, TV and GamePad, or GamePad only. The last choice of every game is remembered.

### Music and sounds
- **Music:** put your own `music.ogg`, `music.mp3` or `music.wav` in `sd:/wiiu/launchiine/` (if there are several, they are tried in that order). It loops while the menu is open. At most 5 MB (bigger files are ignored); `.ogg` is the lightest to play.
- **Sounds:** the built-in sounds are own, synthesized ones. Any of them can be replaced with a file in `sd:/wiiu/launchiine/sounds/` (`.mp3` or `.ogg`, at most 2 MB each; `.wav` and sounds shorter than about half a second may only play once – add some silence at the end):

| File | Plays when |
|---|---|
| `select` | the selection moves |
| `page` | the page changes |
| `folder` | a folder opens |
| `back` | a folder closes / a dialog is cancelled |
| `launch` | a title is started |
| `menu` | a dialog opens |
| `open` | a dialog option is chosen |
| `error` | something didn't work |

- **Games:** like the Wii U Menu, a game starts with its own boot image and boot sound.

### Your own font
Put a `font.ttf` (or `font.otf` / `font.ttc`) in `sd:/wiiu/launchiine/` and restart the menu. It must have at least the Latin letters and digits, otherwise (or if the file is broken) the built-in font is used. Letters missing in your font are left out of names, so use a font that covers the languages of your game names. At most 32 MB. The font's kerning is not used (the GUI library wraps long texts wrongly with it), so letters are spaced a little wider than in other programs.

### Files on the SD card
Launchiine stores settings and cached data in `sd:/wiiu/launchiine/`. Preserve folder preferences and any pending restore marker.
- `names.txt` – cached title names (rebuilt automatically)
- `icons.bin` – cached icons (rebuilt automatically)
- `updates.txt` – latest update versions from the last check
- `lastTitle.txt` – last started title
- `wiidisplay.txt` – last display option of every Wii game
- `screens.txt` – screen layout (X choice)
- `grid-order.txt` – icon positions for each folder and optional storage grouping. The launcher verifies `grid-order.tmp` before replacing its file and can recover a pending swap from `grid-order.prev`.
- `folders.txt` – your folders, their colors and which titles were moved
- `accountChosen.txt` – remembers that the user was already chosen since the console was turned on
- `theme.txt` – `light`, `dark`, `midnight` or `retro90s`. Existing light and dark preferences are supported. The launcher checks a new value in `theme.tmp` before replacing the setting and can recover from `theme.prev` if a swap is interrupted.
- `font.ttf` / `font.otf` / `font.ttc` – optional: your own font
- `restore-men.txt` – tracks a pending return from the original Wii U Menu and is kept if restoration fails
- `gamedb8.txt` – GameTDB info of your games (rebuilt automatically)
- `covers/` – downloaded covers (about 600 KB each); `covers/missing.txt` lists the games GameTDB has no cover for, asked again after a week
- `wiiutdb.zip` and `wiitdb.zip` – optional local GameTDB archives for Wii U and Wii/GameCube. Local copies take priority, including during manual refresh. Replace or remove them to get newer records. These databases contain metadata. Cover images download separately.

### USB titles at startup
The first list is displayed immediately. During the first three minutes, the loader checks
for additional titles in the background. Games reported late appear without restarting the
menu. The loader keeps the names and icons of temporarily missing titles on the SD card.
Only titles reported by the console appear on the grid.

This covers delayed enumeration of an already connected drive. If the original Wii U Menu
also cannot see the drive, check the connection with the console powered off. Never format
a drive that holds your library. See [testing and recovery](docs/usb-startup.md).

### Known limitations
Things launchiine itself doesn't do (yet):
- Software updates and account changes use Nintendo’s own screens. The paired helper must be active for the original menu handoff.
- No Wara Wara Plaza; the TV shows the selected game's info instead.
- Some games have no cover or description on GameTDB, especially eShop titles. Wii / GameCube injects
  are looked up by their name, so a name far from the GameTDB title is not found.
- Starting a Wii U game shows the system's loading screen before the game's intro.

### Roadmap
Planned and requested features are in [ROADMAP.md](ROADMAP.md).

### Reporting problems
Launchiine logs over the network (UDP port 4405, the usual Aroma logging). Please attach the log when reporting a freeze.
A PowerShell one-liner that receives and saves it:
```
$u = New-Object System.Net.Sockets.UdpClient 4405; $ep = New-Object System.Net.IPEndPoint ([System.Net.IPAddress]::Any, 0); while ($true) { $l = [Text.Encoding]::UTF8.GetString($u.Receive([ref]$ep)); $l; Add-Content "$env:USERPROFILE\Downloads\launchiine-log.txt" $l }
```
Builds made with `make VERBOSE=1` additionally log every title, texture and a render heartbeat.

### Development and tests

See the [library and menu architecture](docs/architecture.md) for component responsibilities, event ordering and the tests for each change. The [host and console test plan](docs/usb-startup.md) explains how to exercise the loader, search, catalog, menu commands, title handoff and rollback.

### Building
With Docker (nothing else needed on the host):
```
# Build docker image (only needed once)
docker build . -t launchiine-builder

# make
docker run -it --rm -v ${PWD}:/project launchiine-builder make

# verbose logging build
docker run -it --rm -v ${PWD}:/project launchiine-builder make VERBOSE=1

# make clean
docker run -it --rm -v ${PWD}:/project launchiine-builder make clean
```
Without Docker: install [wut](https://github.com/devkitPro/wut) and [libgui](https://github.com/wiiu-env/libgui), then run `make`.

### Credits
- [Maschell](https://github.com/Maschell) – original launchiine, Aroma, Mocha, libgui and most of the Wii U homebrew environment
- Dimok – the original libgui / GUI code this is built on
- Continuation by vbarros22: direction, decisions, testing on a real Wii U and releases.
- The new code of this continuation was written with AI – Claude by Anthropic – under that direction. Each change was built by the CI and tested on real hardware before it went into a release.
