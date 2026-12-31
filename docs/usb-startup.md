# Testing delayed USB titles

[Issue #4](https://github.com/vbarros22/launchiine/issues/4) records a partial startup with 340 menu titles out of 380 records. A later start listed 409 menu titles out of 508 records. Both lists included 16 homebrew entries. A library can be incomplete even when the count is above 300.

## How the fix works

On an ordinary start, the launcher builds the pointers and grid, presents both displays and then dispatches the title reader. The automatic update badge worker starts after the first successful title scan. Quiet recovery waits for Continue and skips the badge worker.

The reader requests a full list immediately and again at 2, 4, 8, 15, 30, 60, 90, 120, 150 and 180 seconds after it starts. Slow reads or a pause can delay a check. Missed checks are coalesced. The list is read even if the raw count stayed constant, as the set of IDs can change independently of the count. A launch or shutdown stops the worker without waiting for the three minutes to expire.

When you select a USB game or demo, the menu waits for the reader to finish its current operation before checking the installed title. It continues drawing frames while it waits. A pause still unconfirmed after 2.5 seconds returns **System busy. Try again.** There is no queued launch after a timeout, system input or foreground loss. This timeout covers the pause only. Native title checks and shutdown calls can still block. A failed scan, empty USB list or reported media error prevents launch through this path. The title must still pass its live check. If the title has moved between console and USB storage since listing, restart the menu to rediscover it.

The Wii display chooser releases the pause once its metadata checks finish. Confirmation waits for the reader again and repeats the live record check. Cancelling the chooser leaves discovery running.

The worker keeps the first entry for each title ID for the life of this menu session. The render thread receives list changes before updates to the new entries. A short snapshot cannot delete another game's cached name, icon or saved folder assignment. Uninstalled titles may retain cache entries. Cache entries alone cannot create menu icons.

This is startup discovery only. It does not mount a drive, handle hot removal or change the original Wii U Menu. A title that first appears after the last scan needs another menu launch. Late games and retried names are submitted to the existing GameTDB worker. It coalesces incoming snapshots while a lookup runs. A missing match is cached for a week per title, so it cannot suppress lookups for a new USB game. Failed downloads leave the last successful data available. Update badges track the newest installed patch seen across the same startup scans.

## Picker and game details

Open ZL to see a snapshot of game and USB counts. Reopen it to compare counts after scanning. Under **Library and layout → USB status**, compare the device or mount label, successful scans, latest USB game count and distinct games seen so far. **Show latest scan** rereads this snapshot without starting a new hardware scan. If a game exists on both devices, the USB report counts its USB copy while the grid retains the first record.

The GameTDB count under **Library and layout** includes matches without covers. Choose **Refresh GameTDB** once to retry missing records and art. The status message reports when the catalog lookup finishes. Images for the current and adjacent pages can continue loading afterward.

The optional English [Wii U catalog](https://www.gametdb.com/wiiutdb.zip?LANG=EN) and [Wii/GameCube catalog](https://www.gametdb.com/wiitdb.zip?LANG=EN&FALLBACK=TRUE&WIIWARE=TRUE&GAMECUBE=TRUE) can be placed in `sd:/wiiu/launchiine/` under the names `wiiutdb.zip` and `wiitdb.zip`. An invalid local archive will be rejected. Replace it or remove it before retrying online. Existing positive matches remain available if the lookup fails. Online catalog and cover requests use the upstream HTTP services and reveal requested cover IDs to GameTDB. The offline tests use simulated network calls.

## Diagnostics on the console

1. On each cold start open **ZL → Library and layout → USB status**. Note the first USB game time, latest query duration, count and any error stage. A failed query retains earlier counts. Check again at the end of startup.
2. Open **Diagnostics** after scrolling rapidly. Record the mean, peak and slow frames. Let the grid settle for 300 rendered frames and check again. The window covers pre-VSync work only. Compare runs on the same console, output mode, library and theme.
3. In **Cover activity**, record the session totals. Revisit a cached page. RAM hits should increase for available covers. A prefetched image can count as both a disk load and a later RAM hit. Check the number of HTTP requests before and after. **Refresh snapshot** only reads counters. **Refresh GameTDB** explicitly requests new data.
4. Open a system applet, return to Launchiine, swap screens with X, change the selection and repeat. Check that the grid is drawn, only the correct cover or icon appears, and the text layer refreshes in both layouts. Include a folder and an empty search.

## Host checks

From a checkout with Bash, zlib headers and a C++17 compiler supporting sanitizers, run

```sh
CXX=clang++ tests/run.sh
CXX=clang++ tests/run.sh threaded
```

The `quick_menu` suite exercises hit regions, fade timing, invalid samples, layout changes and page targets up to 1,999 simulated entries. The `quick_actions` suite runs the launcher callbacks against simulated input, title lookup and launch endpoints. The `quick_settings` suite uses an in-memory filesystem to check opt-out, full lists, interrupted saves, size limits and invalid data.

The `runtime` suite checks thread creation failures, deferred destruction, mesh alignment, recent-frame statistics, directory races and asset renames. Its file tests are confined to a temporary directory. The default suite also runs the real loader, picker logic, catalog index, metadata worker, ZIP parser, menu commands, update badges, launch adapter and menu restoration logic against synthetic inputs. The [component guide](architecture.md) maps each change to a focused test. It includes delayed USB reports, cancellation, missing files, offline restart, corrupt caches, duplicate title IDs, cross-folder searches and navigation through 700 entries. The threaded suite tests concurrent loading, version updates and catalog cancellation using ThreadSanitizer.

The Build workflow also runs the real codec tests. With the libgd development headers installed, run `tests/run.sh covers` for real palette PNG decoding, JPEG front cropping and RGB565 cache checks. To compare a private library offline, pipe tab-separated GameTDB keys and display names to `tests/run.sh catalog /absolute/path/wiiutdb.zip /absolute/path/wiitdb.zip`. The comparison reports aggregate counts. Keep the catalog archives and personal exports outside the repository.

The `boundary` suite walks the real picker at 299, 300, 301 and 317 titles, including late USB arrival. It changes metadata after a display decision and replaces the path or title before handoff. Final OS requests and display settings are simulated. The `order` suite exercises missing titles, partial writes and recovery. The `updates_worker` suite uses simulated network and disk services.

These tests cannot verify drive electronics, GPU memory, controller events, real frame timing or successful launch on Wii U.

## Console checks before release

Record the initial USB baseline before changing any options. Then follow the [player dashboard checklist](player-dashboard.md) for cross-account isolation, platform filters, physical button prompts, activity, recovery and updates.

1. With the existing library unchanged, establish which USB games appear in the original menu. Identify a few known-working titles across the alphabet. Keep external power connected and leave the USB drive attached throughout each test.
2. Use a test SD setup with a known-good route back to the original menu. Start with the same games and user. Do not install more titles to diagnose a missing drive.
3. Observe three full cold boots. Record the first and final menu counts from the log, including any `Discovered` lines. If necessary wait up to three minutes. Compare the same title IDs across starts. The raw system count includes non-menu records.
4. While entries arrive, page through the grid, search for a known USB title, and open an existing folder. Check for duplicates, jumpy selection, lost folder assignments or blank icons. Verify access to the last page on a library already above 300 titles.
5. Try a four-character product code and a full title ID. Swap screens with X and compare the selection and device label. Close an empty search with B. With the Wii Remote pointed outside a row, A must leave the current choice unchanged.
6. Check a title with a cover and an eShop entry without one. Use ZL → Library and layout to refresh GameTDB and recheck the count. Verify that previously cached details appear offline. Test canceling the account picker and the Wii display dialog. Check ZL from the main grid and from a folder. Verify that the extra folder row leaves the same actions on the other labels. Cancel a folder rename and delete prompt, then confirm the original name and contents remain.
7. Start a known-working game while discovery is running and return with HOME. Repeat after discovery ends. Check that the helper can reopen the original menu and that existing folders survive a reboot.
8. If an original-menu handoff fails, check for `wiiu/launchiine/restore-men.txt` and `men.rpx.launchiine-off` alongside the menu. Never overwrite either menu file. Keep any pre-existing versions separate. The helper accepts only a matching file pair in one environment and keeps the marker on an I/O failure.
9. If the menu hangs or regresses, power down fully before handling the SD. Rename the test `wiiu/environments/aroma/men.rpx` and remove the test helper from the active plugins folder. Restore any pre-existing versions. Leave games, saves and the USB filesystem alone.

### Console checks for HOME, closing software and power

Use a known-working title with a safe save point. Leave the powered USB drive attached. Compare with the original Wii U Menu under the same user. Start from a working recovery route. Do not install the Cemu workload on a console.

1. Boot with console POWER. Record time to first usable grid, final USB count, selected title and both displays. In **ZL → Library and layout → Diagnostics → Frame pacing and icons**, record FPS and P95 after five seconds idle, then after changing pages. Open and dismiss ZR and ZL repeatedly. Check the first opening separately.
2. Try a supported HOME interruption from the menu and with Quick menu open. Return and check focus, screen assignment, sound, controller input, and that the closing press did not activate anything. Record the first restored frame if logging is available.
3. Start the game once. Check picture, sound, controls and saved progress. At a point that supports HOME, press HOME and choose Resume. Verify the same scene continues. Repeat with HOME a second time instead of tapping Resume.
4. Save and wait for the save indicator to clear. Choose **HOME → Close Software**. Verify a fresh launcher appears, including the correct account, last game, both displays and menu sound. Repeat three times, switch to another working game and return. Check a fresh launch reads the last manual save. Do not expect a suspended session after closing.
5. After closing, power off normally. An orange power LED indicates standby work. Leave storage connected and let the console finish. Compare the next console POWER boot with GamePad POWER or HOME if Quick Start is already enabled. Starting a title from Quick Start can skip the launcher. Save and close it normally and verify the return destination.

Stop the test on a freeze, repeat launch, storage prompt, missing save or unexpected user. Record the step, code and time. Do not format or disconnect storage to diagnose a failure.

### Interrupted input and handoff checks

Use a title or folder you can identify easily. Run these checks on a matched test pair with the usual user first. Do not unplug the USB drive.

1. Highlight a folder game with a Remote and press A once. Open HOME where available. Return, release all inputs and point at the same game. The next A should only select it. Repeat after losing IR, reconnecting a Remote, changing to a Classic Controller and using another player’s Remote.
2. Open Settings with the GamePad while someone presses HOME on a Remote with a Classic Controller attached. Check that HOME takes priority when both arrive in one frame. Try X and the Remote’s 1 separately. Each swap should preserve focus and ignore the closing press.
3. Open a search keyboard. Interrupt it, return with touch or B held, then release. It should require fresh input. Cancel a throwaway edit. Disconnect a controller while it owns a prompt and verify another pad can back out.
4. Interrupt a homebrew splash before dispatch if the system permits it. Check for a cancellation message and a usable grid. If **Waiting for Wii U** appears after a switch, record the trace and wait. Use **Restart menu** only if the transition has stalled. Do not repeat a launch.
5. Test the original-menu shortcut before attempting a different profile. Cancel the user change first. Only then confirm a handoff and choose the other profile in Nintendo’s menu. Verify the active Mii before opening any game. Stop if the account or saved progress looks wrong.

### System shortcuts and switching

- Open **ZL → System apps** once during discovery and again after it settles. Check Mii Maker and Daily Log against the installed system apps. Open Mii Maker, exit without changing a Mii and check that the launcher returns. Verify the current portrait. In the picker, choose the active user, then try another user and cancel. Confirm the profile remains the same. On a matched test pair, confirm **Open Wii U Menu**, switch users in Nintendo’s menu, then verify the active user and personal settings on the next Launchiine start. Stop on any unexpected user or freeze. See [startup trace and recovery](recovery.md).
- Check **Wii Menu and channels**, **Edit user Mii**, **WaraWara Plaza** and **Game discs**. Each guide should highlight Cancel. Try Back and Cancel. With the matching helper installed, confirm one handoff to the original menu and verify Launchiine returns after the following menu start. Use a Wii Remote to test the Wii Menu.
- With animation on and the grid on TV, restart. Move several pages, switch to GamePad and immediately move one icon. Confirm focus, current page, search words, favorite row and loaded artwork follow the grid. Repeat during a page animation and with the touch button. Check that each input advances only once and that touches on details cannot start games.
- Swap back and forth rapidly, ending on the original screen. Check for no preference write. Swap once and either let 45 menu frames pass or immediately launch a known-working title. Check the saved orientation on return. A failed preference save should show a message without blocking the swap.
- Launch two known working games in turn, saving and closing each via HOME. When the latest game is highlighted, open **ZR → Previous game**. Verify the other title and storage before pressing **Start**. Repeat with history off and a missing USB title. No shortcut should start a different title when a drive becomes ready.
- Time the same game in three phases. Measure power-on to first usable menu, launch request to title screen and HOME close to first usable menu. Compare repeated runs with the same user, library, display and plugin set. The launcher logs first frame, scan, classification, worker shutdown and launch preparation. The system's own transitions need an external timer.
- With **Grid animation** off, open a known homebrew app and check that the launcher skips its splash. Turn the setting back on to check the splash and handoff. Try a returning applet and confirm a failed launch leaves the library responsive.

### Targeted return checks

- On the computer, run `tests/run.sh restore /path/to/men.rpx /path/to/launchiine_helper.wps` from the repository. It checks section ranges on that pair and tests marker creation and rollback on a separate disposable filesystem.
- When a wireless controller opens a search, close the keyboard and check the prompts before pressing another button. Try again after HOME. Expect the correct labels for the last active controller once it reports a valid sample.
- Open a folder rename or search edit and use HOME during the delay. Return with B or a touch held. Release it, then cancel with a fresh press. No stray action should reach the grid. Repeat after reconnecting the GamePad.
- If a user warning appears, both displays should hide the previous library until the account is verified. Use Nintendo’s menu for changes. Stop if a warning leaves personal rows visible.

### Quick menu checks on the console

1. Wait for the first usable grid. Check the hint strip on Light, Dark, Midnight and Retro 90s. Test Auto, Always and Off. Check for clipping on the GamePad and TV and verify that folder bars, update text and dialogs have priority.
2. Alternate GamePad, Pro or Classic Controller and Wii Remote. Swap the screens with **X** or **1**. Verify the labels, tap targets and TV pointer. A tap after the strip fades should only wake it. Test **B → Quick menu → Console library** with the Remote. Keep **− / +** for paging.
3. Use the top dots and **ZR → Jump to page** on the first and last pages and inside a folder. During search, use **ZR → Quick menu → Jump to page**. Compare page labels and selection while USB titles arrive. A changed target should require another selection. A page jump should never launch anything.
4. Favorite a known working title and a homebrew app. Launch through their detail screens and check recent order on return. Verify delayed favorites can be rechecked. Cancel a clear request, then clear or disable history and check that favorites and last focus survive a reboot.
5. With the built-in sounds, listen for the menu loop and a page change on TV and GamePad. In **ZR → Menu preferences**, disable each channel separately. Start again with both off, then re-enable each from the menu. Confirm that the sounds return. Launch a known-working USB game and compare its sound to a launch from the original menu on the same output. Return with HOME and listen for the menu loop again.
6. Switch music, sound effects and grid animation independently. Check persistence, page snapping, input response and the recent-frame diagnostics before and after. Record the controller, screen, preference and title count if behavior differs.
   - Once out of quiet recovery, check the built-in music with no SD music override. In **ZR → Menu preferences**, turn music on and effects off. Listen on the TV and GamePad for a minute. Note any tick, gap or repeated fragment around 16, 32 and 47 seconds from the start of playback.
   - Enable effects, navigate between pages and listen across another repeat. Restore the previous settings. A sustained buzz or frozen menu is a separate failure. Stop that trial and save the trace.

### Theme checks on the console

1. Open **ZL → Themes**. Confirm the existing Light or Dark choice is marked active. Preview Midnight and Retro 90s on the GamePad and TV, then use Back to check that the prior row stays selected.
2. Toggle between the sample grid and game details. Apply a different theme. Check that only the menu restarts, the new theme persists on the next cold boot and X still swaps screens.
3. Check label contrast in a colored folder, a long title, a missing cover, an update badge and a user selection dialog. Verify the name bubble and Start band leave the selected icon visible. Repeat on both illustrated themes and switch back to the original choice.
4. A theme preference failure should leave the launcher open. Return with Back. Use the normal menu rollback procedure if the test menu cannot start.

### Additional checks for this branch

- Compare an existing Wii-mode inject and an ordinary game under the same account from both menus. For a title with a known working GamePad option, cancel the prompt once, then try the known setting. Record which screen or error appears. [Upstream issue 3](https://github.com/vbarros22/launchiine/issues/3) has no specific failing game to reproduce.
- Move one icon to another page, restart, check both screens and reset the order. Turn storage grouping on and off. Verify prior folder moves and searches. Check long lists with touch or a pointer as well as buttons.
- Open controller pairing and Download Management if present, then return. Review update versions online and offline. Confirm that merely opening a detail or a user guide initiates no changes. Compare the default account label with the original menu.
- Test the original menu handoff with the matching helper. Confirm Launchiine returns on the following menu start before relying on the shortcut.

When reporting a failure, include the app version, approximate USB startup time, initial and final counts, and whether the stock menu sees the same drive. Remove account names and device identifiers from logs.
