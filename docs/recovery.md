# Recovering Launchiine

**Keep the original Wii U Menu available.** Launchiine runs after Aroma has started. A bad or missing executable, a failed plugin, a broken SD card or an early loader failure can prevent this code from running. Keep a known working copy of the matching menu and helper off the card. Disable both Launchiine components while powered off to return to the regular Aroma menu path. Never overwrite system titles.

## Starting with minimal preferences

* To request recovery before the desktop loads, put a file named `safe-mode.txt` in `sd:/wiiu/launchiine/`. The entire file must be the ASCII text `launchiine safe v1` followed by one LF newline. No BOM, spaces after the text or CRLF. Leave it in place to keep starting in recovery. Remove only this file to stop requesting recovery.
* Automatic recovery uses two startup markers in that directory. Keep other writers such as FTP clients away from these files while the menu runs. Two unfinished starts trigger recovery on the next start. A scan must succeed and the grid must accept input, even if empty. The monitor checks every 30 frames and retires recognized markers once the grid is available at least 120 frames after the first such check. A normal exit after rendering also retires them. Manual mode leaves those markers alone. An unwritable directory can prevent automatic detection.
* Wait at the initial recovery prompt to isolate the launcher’s title reader. Pressing **B** keeps this prompt open. Choosing **Original Wii U Menu** here leaves the Launchiine title reader stopped. Other Wii U services may access the drive independently.
* Choose **Continue with active user** to begin scanning games. Expect Classic on the GamePad with menu audio and optional features off. Recovery skips the saved screen swap, portrait and automatic user prompt. **−** still opens a text-only picker. **Original Wii U Menu** requests a one-time handoff. If its preflight fails, the dialog shows the reason and still lets you continue.

**Older beta builds.** The Wii U toolchain pinned by this project rejected the original marker creation flags during Cemu testing. A missing marker in those builds cannot establish a healthy boot. The revised writer checks for an absent file and opens it in append mode without truncating existing data. Avoid concurrent edits on the SD.

## Changing users

A freeze with a repeating sound was reported while changing users in beta `50d5f7d`, followed by another freeze on startup. Disabling the menu and helper together restored normal startup in that test. No crash dump established the cause. Until the new path is validated on hardware, use Nintendo's menu for family account changes.

In a normal launch with no default user, selecting the current user records a boot timestamp in `accountChosen.txt` to suppress repeat prompts for this boot. The file contains no name or account ID. Launchiine reads the active account from the system each time it starts.

If Launchiine cannot verify the active account at startup, it uses read-only preferences. **Retry user check** checks the system again. If that succeeds, confirm the active user in the text-only picker. Restart normally to reload personal settings. For an unselected or changed account, use **Original Wii U Menu**. If the helper is unavailable, use the powered-off rollback procedure. The optional trace records this prompt as `user-check`.

Choosing another user opens a confirmation with **Back to users** selected. **Open Wii U Menu** requests the same one-time handoff as the original-menu shortcut. Select your Mii and **Switch User** there. You must choose the user again in Nintendo's menu. Launchiine leaves the active account in place while it is running. If the handoff is unavailable, return to the picker. If the menu stops responding again, use the [powered-off rollback procedure](../README.md#return-to-the-original-menu).

### Returning from HOME or a system applet

A normal foreground return checks the active slot and persistent account ID against the current session. If either differs or the system cannot supply an identity, pending keyboard actions and library callbacks are discarded. Both displays hide the previous library until the active account is verified and confirmed. **Retry user check** requires a matching user before letting you continue. Use **Original Wii U Menu** to choose a different user. Quiet recovery skips the account query.

If the system returns to the same launcher after it shut down its workers for a game, theme or menu request, the grid stays locked and hidden on both displays. Wait for the transition. If it has clearly failed, **Restart menu** explicitly requests a new menu. There is no automatic second launch. This prompt requires an actual foreground return to the same process. It cannot detect an OS hang or a call that never releases the foreground.

**Original Wii U Menu** checks for one menu and no interrupted restore. It checks the menu and helper sizes, headers and declared section ranges using the WUT layout for this build. A damaged or differently packaged pair can fail this check. Passing it does not verify file contents. Check both hashes against the approved package.

The launcher blocks a reported plugin reload, two known copies of the helper, or a complete plugin list with no helper. Older or incomplete reports can leave activation unverified. The launcher creates and reads back a fresh marker before temporarily renaming its own file. A file check alone cannot confirm that Aroma will run the helper. Keep a powered-off rollback available.

## Repeated USB disconnection

If the Wii U reports a disconnected USB device, pause launches, installs and updates. Do not format or initialize the disk. A powered enclosure and visible tiles cannot verify the data connection. Compare the normal Nintendo menu on a cold start without the SD card. Keep the USB setup unchanged and check the menu without starting a game. Only handle cables after full shutdown and the end of drive activity. Compare one change at a time. See [Nintendo’s USB storage instructions](https://www.nintendo.com/en-gb/Support/Legacy-system/Compatible-USB-storage-devices-676063.html).

The grid keeps previously listed titles. When an uncached USB title disappears during its initial read, later search and emulator entries can wait behind it until it returns or the final scheduled scan at 180 seconds. The final batch publishes placeholders for any remaining missing details. The launcher still requests a live check before starting a game.

**USB media error** means the filesystem reported a media error or a device that was not ready while the launcher opened, read or closed a USB icon. Stop testing games and check the original menu after a full shutdown. This warning alone cannot identify the physical cause.

The loader stops background USB name and icon reads for the rest of this session, even if the operating system still lists every game. The dashboard skips the USB free-space check. Cached details and internal titles remain available. Missing details can appear as placeholders. A missing or malformed icon by itself does not trigger this protection. A new launcher session tries again. Scheduled title scans and the separate pre-launch check still run. The protection cannot cancel a blocked call or prevent an error the system handles before returning to the launcher.

## Optional startup trace

On builds with this feature, create `sd:/wiiu/launchiine/diagnostics.txt` while the console is off. Its exact contents must be `launchiine diagnostics v1` followed by one LF newline, with no BOM. Remove the request file to disable logging on the next start. Earlier builds including `50d5f7d` did not write this trace.

* `boot-trace.txt` in that directory begins with `launchiine trace v1`. Each new `boot` starts a session. The trace contains stage names only. There are no account IDs, names, game IDs, addresses or per-frame writes. A trace ends at 8 KiB or earlier if a write would exceed the limit. Preserve a full log on a computer and move it aside before another test.
* `window-init` precedes the window constructor. `pointers-ready` follows creation of the four controller pointers. `view-init` precedes grid creation. Normal startup now presents the first frame before starting library discovery. Recovery also requires **Continue with active user**. `library-start` is recorded immediately before dispatching the title worker, and `library-dispatched` follows the dispatch. Neither establishes that a scan succeeded. `updates-start` marks the automatic version check after the first successful scan on ordinary starts. Older builds can omit these stages or start discovery earlier.
* `usb-launch-wait` requests a pause in background title reads before the live launch check. `usb-launch-check` means the reader acknowledged the pause. A Wii display choice requests a fresh pause. Look for `usb-launch-cancelled`, `usb-launch-timeout` or `usb-launch-unavailable` if no check followed. `launch-stop` and `launch-stopped` bracket worker shutdown. These stages do not confirm that a game ran.
* After closing software, compare the previous session’s `render-stopped` with the next `boot`. A fresh process initializes both displays again. A same-process return can instead show `foreground-restored`. A missing marker can also reflect a failed SD write or an interrupted shutdown.
* When tracing is enabled, the existing 30-frame heartbeat samples the latest completed title snapshot. `usb-games-listed`, `usb-no-games`, `usb-count-dropped` and `title-scan-failed` describe changes in those snapshots. A failed scan retains previous counts. A snapshot can miss a brief interruption. None of these events establish a physical cause or identify a game. No new device queries run for logging.
* `usb-media-error` records the first observed USB icon media failure in the session, even if the title count never changes. A freeze before the next heartbeat can leave no trace of that failure.
* Look for `recovery` or `preferences`, `audio-off` or `audio-setup`, `first-frame`, `library-scan` and `grid-interactive`. The last two can occur in either order. The empty grid may have no `grid-interactive` line. `startup-complete` records the automatic monitor retiring its markers. Manual recovery does not create or retire them. If marker deletion fails, the logger reports the failure once and the trace attempts to record `marker-cleanup-failed`. Check the card while powered off. A full or read-only card can also prevent tracing.
* During a switch, `picker-confirm` can be followed by `user-retained` or, after explicit confirmation, `user-handoff`. A failed preflight records `handoff-blocked`. `menu-request` means the system call is about to run. `exit-begin` and `render-stopped` bracket render teardown.
* A normal return records `foreground-release` and `foreground-restored`. An intervening `foreground-user-check` means the account could not be matched. A late return to the stopped launcher records `handoff-returned`. Choosing Restart menu records `menu-restart`.

* Each line is closed separately. A power loss can still lose writes. An incomplete line can be labelled `[incomplete]` on the next boot. This is a progress record, not a crash dump. A buzz alone cannot identify a sound, account or storage fault.

## Recovering a preference file

Quick settings are scoped to the active shared or personal directory. Launchiine verifies the staged bytes, rechecks the current file and retains one readable revision in `quick-settings.prev` where possible. It reads that revision if a rename was interrupted. If the primary file is present but damaged, the launcher can read the previous shared settings in read-only mode. For personal settings, that fallback also requires an intact `personal=1` line at the start of the current file. A torn header, an unreadable file or an opt-out leaves the older personal history hidden. Inspect both files with the console powered off before removing a damaged primary. A newer, unrecognized format may simply require the newer launcher.

Privacy changes such as clearing history can discard the previous revision. The journal is limited to quick settings. It cannot guarantee FAT power-loss durability, restore missing saves or repair files outside this directory. A partial staged file is never treated as committed. Do not remove unknown files to force a save.

## Before applying an update

The updater checks for `launchiine/safe-mode.txt`, `launchiine/restore-men.txt` and `environments/aroma/men.rpx.launchiine-off` under `sd:/wiiu/`. Even a partial or unreadable marker blocks the update. The updater checks again after verifying the staged pair and before renaming either file. Finish recovery first and avoid concurrent FTP writes while updating. These checks cannot lock out another writer or make a FAT rename sequence atomic.
