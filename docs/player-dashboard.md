# Player dashboard beta

Follow the [roadmap](../ROADMAP.md) in order. Use the same build of the menu and helper throughout. Record the commit, Aroma and Bloopair versions, controllers, first and final USB counts, and any exact error. Keep personal account identifiers out of reports. Run the [standard console checks](usb-startup.md#console-checks-before-release) first.

## Libraries and layouts

Try the [living plaza and gallery](plaza.md) with motion on and off. Test the three right edges on a full page, then a page with one tile. With the grid on TV, test all four Wii Remote channels. Confirm that a second Remote cannot finish the first Remote's selection. Lose and regain tracking, reconnect, and try an empty slot, an arrow and a tile near the edge. Only a fresh second press on the selected tile should open it.

1. **Personal library**. Note a shared favorite. Choose **ZL → Library and layout → Dashboard and profiles → Use my own library**. The confirmation starts on Cancel. Personal settings initially inherit display, audio and privacy preferences with empty favorites and recent launches. Add one favorite, change the layout and restart. Switch Wii U users and verify both lists independently. Select **Switch to shared library** and check that the first favorite is still present. Returning to personal restores your saved list.
2. **Search**. Press **+** or open **Browse by platform**. Try a game inside a folder, its four-character product code, its 16-digit title ID, and a name with an accent. Try `nes` followed by `@nes` and compare `@snes`. Confirm a USB Virtual Console game is excluded by `@console`. Check that searching for a single digit or letter does not match a storage label. Open **Browse by platform** from each entry point and press Back to return to its parent. Leave a search open while USB games arrive. **B** should keep the selected game when it belongs to the original view, otherwise restore the previous selection.
3. **Classic and Covers**. Select a game, change the layout and swap displays with **X**. Check the first and final page, a partially filled page and a title with no artwork. Posters load on the current page, replacing the icon when ready. Visit pages 1, 2, 3, then return to page 2 and wait for neighboring covers to load. Check that visible posters stay in place. Test rapid paging while missing covers are still loading. Verify the selected title before starting a known-working game.
4. **Rows**. Add two favorites and launch one other game. Move horizontally through each row and vertically between rows. Verify that each row remembers its position. With six or more titles in one row, use the arrows or L/R to reach the sixth entry without changing collections. Page dots still jump through the full ordering in groups of 15. Set **First row** to Recent and turn history off. Favorites should become the first row. Check empty rows. Favorites take priority over Recent, then Library shows remaining top-level entries and folders. Try touch, pointer, an existing folder and page jumps. Check that no game is started by moving focus.

A profile stores quick settings under `sd:/wiiu/launchiine/profiles/<eight-digit-persistent-ID>/quick-settings.txt`. Shared mode remains the default. The opt-in needs a valid Wii U account ID and a readable settings file or a new file location. A damaged personal file blocks writing to prevent accidental changes to the shared list. Only the shared library uses the shared startup selection. Personal mode uses recent launches when available. Games, saves, folders, manual icon positions, themes, screen configuration and artwork stay where they were. The library preference changes how the menu displays games. It does not hide installed games from other users.

| Filter | Meaning |
| --- | --- |
| `@usb`, `@console` | Reported USB or internal storage |
| `@wiiu`, `@wii`, `@homebrew`, `@system` | Wii U games, Wii-mode titles, Aroma apps or system apps |
| `@vc`, `@nes`, `@snes`, `@n64`, `@nds`, `@gba`, `@tg16` | Virtual Console and recognized systems |

Use one leading filter with optional words, such as `@usb mario`. The platform hints come from the title type and product code. Injects can look like the donor title, including GameCube games that use a Wii-mode wrapper. This index covers entries visible to Launchiine. A loose ROM or disc image requires its own launcher.

### Search and readability checks

- On a cold boot, pin a broad search such as `@usb`. Confirm the first ranked result settles at 1 as metadata arrives. Move to another entry, swap screens and wait for the remaining USB games. Check that the chosen ID stays selected.
- Press **+** twice across two searches. Check prefilled text, cursor position, accents, a case-only edit and Cancel. Enter a term with no matches. Try all three controls using GamePad touch and a Wii Remote on the TV. Pressing the old folder tab area should do nothing.
- Try each sort with two favorites. Turn history off and check that **Recent first** disappears. Change the filter twice, clear it, then clear the search. Check the saved icon order and folder membership.
- Test the confirmation for replacing a pin, Cancel, unpin and restart. Switch between personal and shared settings. A new personal library should have no inherited pin. Unpin before testing with an older build that cannot read quick-v3.
- Try Automatic, Classic and Atkinson Hyperlegible across the four themes. Check long names and controller prompts on both screens from normal seating distance. Switch between GamePad, Xbox, PlayStation and Wii Remote. Verify that remapped controls agree with Controller Center.
- Use the isolated [Cemu profile](cemu.md#search-and-typefaces) for interrupted-start checks. Confirm recovery ignores the pin and custom font. Reboot normally and check that both return.

## System dashboard

5. **Play activity**. Highlight an installed game. Open **ZL → System dashboard → Play activity**. Compare hours, minutes and count against the Wii U activity log for the current user. Confirm the ten most played entries are ordered by time, then count. Look up the same game as another user. A missing service or record should show an unavailable message. Launchiine reads the console's records on demand. Its recent-launch list records requests, which can fail after handoff.
6. **System information**. Compare the USB, console and SD app counts before and after discovery using **Refresh**. Inspect USB storage diagnostics. Check the GamePad battery and open **Aroma plugin files**. Compare **Loaded plugins** with **Files on SD** and the pending reload status. Follow the [Aroma controls guide](plugins.md) to verify settings in the overlay. Storage numbers represent title counts.

## Controller Center

Try a [per-game profile](emulators.md#controller-checks) with two controllers. Check that a changed mapping prompts before launch and that Back from pairing never starts the game.

7. Open **ZL → Controller Center → Pair Wii Remote or Wii U Pro**. Use the system sync screen and press SYNC on the controller. If the screen does not appear, try SYNC on the console. Return and choose **Refresh connected devices**. For a supported Bloopair pad choose **Pair Bluetooth controller**. Check **Pairing tips** or open Koopair when detected. Use **Refresh connected devices** after pairing or changing a mapping. Inspect the battery and mapping source for the GamePad and each wireless channel. Select **Test buttons** or any mapping row. Press the four face buttons and both shoulder pairs. Exit with a GamePad tap or hold the two buttons mapped to Wii U A and B. A question mark marks an unassigned, unsupported or ambiguous button on an active map. If either exit button is unknown, use an available Start or Back action or tap the GamePad. Swap controllers while the hint strip is visible and verify Back in a submenu. Disconnect, reconnect and repeat.

| Action | Wii U | PlayStation default | Xbox default |
| --- | --- | --- | --- |
| Start or open | A | Circle | B |
| Back | B | Cross | A |
| Swap screens | X | Triangle | Y |
| Organize | Y | Square | X |
| Settings and Quick menu | ZL and ZR | L2 and R2 | LT and RT |

The physical names follow the last active input. Supported controllers use the existing [Bloopair 1.1.0 interface](https://github.com/GaryOderNichts/Bloopair/tree/v1.1.0/libbloopair). A recognized mapping can change these defaults. Check the reported source in Controller Center. Other versions and unidentified devices use Wii U labels. Test one custom Koopair layout, a Wii Remote and a standard Wii U Pro Controller. The tester shows mapped button events. Pairing, persistent remapping and in-game behavior remain with the console and controller tools.

## Startup recovery

8. Test in a disposable [Cemu profile](cemu.md#test-the-dashboard-and-recovery). Two incomplete starts leave `startup-1.pending` and `startup-2.pending` under `wiiu/launchiine/`. The next start offers **Continue with active user** and **Original Wii U Menu**. Recovery starts in Classic with built-in resources and temporary quick settings. Audio, motion, launch history, automatic catalog refresh, update checks and automatic controller identification start off. Staged updates are blocked.

![Recovery choices in a disposable Cemu profile](screenshots/startup-recovery.png)

Check that startup markers remain while the recovery dialog is open. Allow at least 120 frames after the first successful scan with an accessible grid, or exit normally after rendering. The next automatic start should use your existing settings. A manual safe-mode request stays active until removed. A failed original-menu request should keep the recovery dialog open with the reason. Use **−** to check the text-only picker. See [recovery and diagnostics](recovery.md). The monitor needs writable storage and a working launcher executable. It cannot fix a failure before the monitor runs. For a persistent loop, fully power off and follow [manual rollback](../README.md#return-to-the-original-menu). Do not deliberately interrupt power on the console.

## Update a test installation

9. Use separate test media and keep a known-good matching pair on the computer. This updates Launchiine itself. Game updates remain a separate option. This beta requires a computer to fetch a published release. No files are downloaded automatically by the update screen.

1. On a computer with Python 3, choose a published numeric tag from [our releases](https://github.com/Victor-Villacis/launchiine/releases). Run `python3 tools/prepare_update.py v1.2.3 ./staged-release` from the repository, replacing the example tag and choosing a new directory. The tool requires the matching ZIP, its GitHub SHA-256 digest, expected size, exact paths and valid executable headers. A successful staging run changes only the output directory.
2. Transfer only the freshly prepared `men.rpx`, `launchiine_helper.wps` and `manifest.txt` to an empty `sd:/wiiu/launchiine/update/` with the console powered off. Keep the directory under your control. The console checks lengths, headers and CRC32 for transfer damage. These checks cannot authenticate a replacement package. Use only a release you trust.
3. Start the current version. Open **ZL → System dashboard → Launchiine updates → Review staged update**. Check the running and staged versions. Local untagged builds show **development**. An incomplete previous pair must block a second update. Verify Cancel leaves the installed pair intact. Review again and explicitly choose **Verify and apply** only when ready. The beta permits an intentional downgrade. Leave the console powered throughout the operation.
4. After success, fully shut down and restart. Check the menu, USB library, controller input, original-menu handoff and next startup. The updater retains `previous.rpx` and `previous.wps` in the staging directory. Preserve these until the replacement has passed testing. Move them to the computer before staging another release.

Only the standard Aroma paths are supported. A pending original-menu handoff or existing rollback pair blocks replacement. Renaming both files on FAT is a sequence of operations. A detected error triggers reverse moves, but a power loss or filesystem failure can still require computer recovery. If interrupted, preserve the active and staged files before editing anything. With the console off, move the incomplete pair out of Aroma. Restore a known-good menu to `wiiu/environments/aroma/men.rpx` and its matching helper to `wiiu/environments/aroma/plugins/launchiine_helper.wps`. If in doubt, leave both out and follow the manual rollback guide.
