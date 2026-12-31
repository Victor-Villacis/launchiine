# Wii U hardware handoff • intermittent freezes and USB error 160-2713

**Open investigation, 30 December 2026.** The last affected SD build was [923e1fe](https://github.com/Victor-Villacis/launchiine/commit/923e1fe196c032e6081990f32a637da5e2af3806) from [#30](https://github.com/Victor-Villacis/launchiine/pull/30). [#31](https://github.com/Victor-Villacis/launchiine/pull/31) at [5ac1af0](https://github.com/Victor-Villacis/launchiine/tree/5ac1af03c4619c0b104f5270dfb4fa637051f9d0) is the proposed fix. **It had only been tested locally and in Cemu at collection time.** Start by identifying the actual card build. A later install may change the answer.

[Source revisions](#get-the-right-source-on-another-computer) · [Physical trials](#physical-observations-and-controls) · [Card check](#inspect-an-sd-card-or-a-copy-without-changing-it) · [Code map](#where-to-instrument-in-5ac1af0) · [Tests](#reproduce-the-tests) · [Open leads](#independent-leads-to-pursue) · [Trace](#original-stage-trace)

Two questions deserve independent investigation.

1. Why did two fresh menu processes stop at the same point after a previous render shutdown? Is the trigger in startup, the preceding teardown, or an OS or plugin interaction?
2. Why did the OS report USB removal while browsing or launching early even though the drive stayed powered? Can simultaneous metadata and launch requests explain this, or does it occur without either?

Treat these as separate failures until evidence connects them. The last recorded event is a lower bound on progress. No exception stack or crash dump was recovered.

## Get the right source on another computer

The [exact candidate diff](https://github.com/Victor-Villacis/launchiine/compare/923e1fe196c032e6081990f32a637da5e2af3806...5ac1af03c4619c0b104f5270dfb4fa637051f9d0) is available on GitHub. The development line was `feat/platform-shelves` ([#27](https://github.com/Victor-Villacis/launchiine/pull/27)). A default-branch checkout may lack the fixes. The commands below use a fresh clone and GitHub's PR refs. The two worktrees are for comparison, never for automatic deployment.

```sh
git clone https://github.com/Victor-Villacis/launchiine.git
cd launchiine
git fetch origin refs/pull/30/head:refs/remotes/origin/pr-30 refs/pull/31/head:refs/remotes/origin/pr-31
git worktree add --detach ../launchiine-card 923e1fe196c032e6081990f32a637da5e2af3806
git worktree add --detach ../launchiine-candidate 5ac1af03c4619c0b104f5270dfb4fa637051f9d0
git diff --stat 923e1fe 5ac1af0
git diff 923e1fe 5ac1af0 -- src tests
```

The #30 merge `584ca64` has the same source tree as `923e1fe`. The handoff is independent of #31. All candidate symbols below refer to the pinned revision, even if the PR advances.

## Physical observations and controls

- Wii U 5.5.6, Aroma, `wiiu_menu` default, 128 GB FAT32 SD, Classic layout, music and effects enabled. The last affected setup used standard startup. A separately wall-powered 1 TB drive in a USB 3.1 enclosure stayed attached to the console. The power LED stayed on during the reported errors. This says little about the data path.
- **Control A** — without the SD, the original menu listed games, a USB game played and a game update completed. **Control B** — with the same SD, Aroma and 14 plugins present, removing only the Launchiine menu override restored the original menu. The helper remained present with no restore request. Neither control produced a freeze, buzz or USB error in those trials. Exposure time and exact sequences were not matched.
- **50d5f7d** — loading and search worked. Changing users froze the menu with repeating sound. Power cycling produced another freeze once the grid appeared. The profile-choice file contained a boot timestamp, no account ID. All 196 name/icon records parsed. The original menu worked after disabling the pair. There was no stage trace in this build.
- **cb8537c / #28** — after a failed software update, the return to the menu froze. Restarting could freeze again. The OS reported **160-2713** during recovery and later while browsing with icons visible. A game also started after dismissing a sign-in error. The owner reported **105-4069** during update and **102-2611** during authentication. Keep those prompts and the earlier deleted-NNID message separate from the storage investigation. No evidence connects them to the freezes.
- **923e1fe / #30** — slow population, a USB removal warning on an early launch, then a Virtual Console game that played but froze silently on HOME → Close Software. After restart some launches and closes succeeded before another close froze with a repeating buzz. The exact code of the later removal warning was not reconfirmed. There is no reliable game-to-trace mapping. Saved focus or recent history cannot establish which game failed.

## What the SD actually recorded

The [stage-only trace below](#original-stage-trace) contains the entire 763-byte #28 prefix followed by 1,900 new bytes from #30. Numbering restarts per build in this table. There are no timestamps, thread IDs, stacks, OS codes, title IDs or user identities in it.

| Build and starts | Last recorded progress |
| --- | --- |
| #28 • 1, 3, 4 | End at `window-init`. Start 1 was in recovery with audio off. Starts 3 and 4 used ordinary startup. |
| #28 • 2, 6 | Reached `render-stopped`. |
| #28 • 5, 7 | Start 5 ended at `library-details` in recovery. Start 7 reached `startup-complete`. |
| #30 • 1 | Deliberate quiet recovery. After Continue, `usb-no-games` changed to `usb-games-listed`. Last event was `foreground-release`. |
| #30 • 2, 3, 4, 6, 7, 8 | All reached `render-stopped`. Starts 2 and 6 also restored foreground. Start 2 opened the picker without a recorded confirmation. Start 8 released foreground before the first details marker and retired the startup marker on exit. |
| #30 • **5 and 9** | Both end at **`boot → preferences → audio-setup → process-init → window-init → library-start`**. Both follow `render-stopped` in the previous session. Neither reached `view-init`, `user-tile`, `first-frame` or a logged scan. |

On #30, `Updates::start()` ran before `library-start`. The latter preceded `std::async` dispatch. Four pointer textures were built before `view-init`. The trace cannot distinguish dispatch, the concurrent loader, pointer creation or a lost write. #28 lacked these finer markers. One incomplete silent start weakens an audio-only theory. A buzz alone cannot identify a thread.

No #30 session recorded `usb-media-error`, `title-scan-failed` or `usb-count-dropped`. USB status is sampled every 30 rendered frames. A blocked render loop, a call that never returns or a failed log write can hide the cause. The filesystem check returned 0 with an unset free-space hint. A clean FAT check says nothing about the Wii U USB filesystem.

## Changes already tried

| Revision | Change and remaining limit |
| --- | --- |
| `fe7b223`, `acef4e5`, `b7ae0f5` | Repeat discovery, device/update reporting, then overlap loading with view setup. Compare the timing changes if bisecting. `GameList.cpp` and `Updates.cpp` were identical in `50d5f7d` and `cb8537c`. |
| [#25](https://github.com/Victor-Villacis/launchiine/pull/25) • `b96b9fb`, `3d9d334` | Sent account changes to Nintendo's menu, guarded identity and service failures, fixed incompatible recovery-marker creation flags on Wii U and added opt-in tracing. The original profile freeze still has no confirmed cause. |
| [#26](https://github.com/Victor-Villacis/launchiine/pull/26) • `5daa901`, [#27](https://github.com/Victor-Villacis/launchiine/pull/27) • `5153f00`, [#28](https://github.com/Victor-Villacis/launchiine/pull/28) • `cb8537c` | Library and platform shelves, then foreground, user-privacy, controller and interrupted-handoff guards. Also bounded stereo decoding, smoothed the music loop and guarded duplicate cues and mixer shutdown. The #28 trace contains incomplete starts with and without audio. |
| [#29](https://github.com/Victor-Villacis/launchiine/pull/29) • `5709e7a` | Quiet recovery waits for Continue before discovery. Skip stale USB metadata after failed scans or loss of the original path. A drive may remain listed despite failed reads. |
| [#30](https://github.com/Victor-Villacis/launchiine/pull/30) • `923e1fe` | An explicit raw icon FS media failure suppresses further USB metadata and dashboard space queries for this session. Cached details survive. Scheduled MCP scans and live preflight remain. This cannot interrupt a blocked call. |
| [#31](https://github.com/Victor-Villacis/launchiine/pull/31) • `5ac1af0` | Build pointers and present the first frame before normal discovery. Start automatic badges after a successful scan. Require the background reader to acknowledge a pause before USB launch checks. Handle HOME, lost foreground, timeout and unavailable storage without a queued launch. Reacquire and recheck after Wii display selection. **No physical verdict yet.** |

## Inspect an SD card or a copy without changing it

Start with a read-only mount or a private snapshot. Keep the 1 TB drive on the console. Avoid repair, format, initialization, reinstall, account changes or deletion of recovery markers. Preserve the original trace before another boot. Do not upload the card, account data, library exports, keys, saves, caches or game packages. This investigation requires no NAND writes.

Run this Python 3 check from the host. Set the argument to the root of the mounted SD or its copy. It prints hashes, presence flags and stage summaries. It numbers sessions across both builds. Only share output after reviewing it for private data. The prefix test also works if another session has appended events.

```sh
python3 -B - "/path/to/card-or-copy" <<'PY'
from hashlib import sha256
from pathlib import Path
import re, sys

sd = Path(sys.argv[1])
app = sd / "wiiu/launchiine"
aroma = sd / "wiiu/environments/aroma"
if not app.is_dir() or not aroma.is_dir():
    raise SystemExit("Check the SD root")
for path in (aroma / "men.rpx", aroma / "plugins/launchiine_helper.wps"):
    print(path.name, sha256(path.read_bytes()).hexdigest() if path.is_file() else "absent")
for name in ("diagnostics.txt", "startup-1.pending", "startup-2.pending",
             "safe-mode.txt", "restore-men.txt"):
    print(name, (app / name).is_file())
trace = app / "boot-trace.txt"
if not trace.is_file():
    raise SystemExit("No trace file")
raw = trace.read_bytes()
print("bytes", len(raw), "sha256", sha256(raw).hexdigest())
print("same first 2663 bytes", sha256(raw[:2663]).hexdigest() ==
      "3f753c29c7b47c60b5f4dcc089f3092e98bc581b66253ba8a33537eaceb05ff2")
if not raw.startswith(b"launchiine trace v1\nboot\n"):
    raise SystemExit("Unexpected trace header")
sessions = []
for line in raw.splitlines()[1:]:
    if line == b"boot":
        sessions.append([])
    elif re.fullmatch(rb"[a-z-]{1,48}", line):
        sessions[-1].append(line.decode("ascii"))
for number, marks in enumerate(sessions, 1):
    print(number, " -> ".join(marks[-6:]) or "boot only")
PY
```

**Known #30 SHA-256 values** from the [installed build](https://github.com/Victor-Villacis/launchiine/actions/runs/52846929152)

| File | SHA-256 |
| --- | --- |
| `wiiu/environments/aroma/men.rpx` | `515dcc024fc508f9b008991ece602c8223a70f9667b70986ba1eecfd83b19790` |
| `wiiu/environments/aroma/plugins/launchiine_helper.wps` | `214f56ceeda7a910944ff0d0844fbd1b188b91237087feb28bd1d17cbed75762` |

At collection, `wiiu/launchiine/` held `diagnostics.txt`, `boot-trace.txt` and only `startup-1.pending`. No manual safe-mode or menu restore request was pending. The initial #30 recovery was intentionally staged with two markers. A single remaining marker is consistent with an interrupted start. It cannot identify a user or cause. `startup-complete` can also be emitted on orderly exit.

- Record `quick-settings.txt` and `quick-settings.prev` privately. The incident used `quick-v6`, Classic, favorites first, hints auto, music/effects/motion enabled and no `fast=1`. The planned Fast setting was separate from this snapshot. Retain `screens.txt`, `accountChosen.txt`, `lastTitle.txt`, `updates.txt`, `names.txt`, `icons.bin` and `library-v1.tsv` for private comparison. The offline catalog and SD installers cannot verify USB availability.
- The 14 plugin filenames in the snapshot, without `.wps`, were `AromaBasePlugin`, `HomebrewLoader`, `Inkay-pretendo`, `drc_region_free`, `evwii`, `ftpiiu`, `homebrew_on_menu`, `launchiine_helper`, `papaya-hud`, `regionfree`, `screenshot`, `sdcafiine`, `stylemiiu` and `swipswapme`. Presence does not prove runtime activation. Compare versions, enable state and hashes privately before attributing a conflict.
- The opt-in trace requires the exact text `launchiine diagnostics v1` followed by LF. It closes each write, stops at 8 KiB and can stop earlier on errors. Preserve the bytes, including torn lines. See [recovery](recovery.md) and [rollback](rollback.md).

## Where to instrument in 5ac1af0

Paths are relative to the [candidate tree](https://github.com/Victor-Villacis/launchiine/tree/5ac1af03c4619c0b104f5270dfb4fa637051f9d0). Compare the same paths on #30 before interpreting the order of events.

| Boundary | Files and functions | Interpretation |
| --- | --- | --- |
| Startup | `src/entry.cpp`, `src/Application.cpp` (`procUI`, `executeThread`), `src/menu/MainWindow.cpp` (constructor, `firstFramePresented`, `startTitleLoader`, `startUpdatesWhenReady`) | `pointers-ready` follows the four pointer images. `first-frame` precedes the VSync wait. Normal dispatch follows that wait. `library-start` → `library-dispatched` brackets the async call. Neither proves worker entry. `library-scan` precedes automatic `updates-start`. Quiet recovery waits for Continue and skips badges. |
| Discovery and cache | `src/game/GameList.cpp` (`Loader`, `readIcon`, `waitWhilePaused`, `pollEvents`, `uploadVisible`), `GameList.h`, `StartupScan.h`, `UsbStatus.h` in the same directory | Scheduled full snapshots at 0, 2, 4, 8, 15, 30, 60, 90, 120, 150 and 180 s from discovery. Missed deadlines coalesce, so fewer than eleven scans can be normal. The grid keeps the first record per ID. Compare latest USB count, distinct entries and the exact target path. A visible cached icon does not establish readiness. |
| Filesystem | `src/fs/FSUtils.cpp` (`LoadFileRawFS`), `src/system/UsbTrace.h`, `src/system/DashboardStatus.h` | #30 detects `FS_STATUS_MEDIA_ERROR` or `FS_STATUS_MEDIA_NOT_READY` on icon open/read/close. Separate returned error, hung call, stale title list and missing file. Check client setup/deletion and other metadata paths independently. |
| Launch gate | `src/menu/MainWindow.cpp` (`withTitleAccess`, `inspectTitle`, `askWiiDisplay`, `dispatch`), [UsbLaunchWait.h](https://github.com/Victor-Villacis/launchiine/blob/5ac1af03c4619c0b104f5270dfb4fa637051f9d0/src/menu/UsbLaunchWait.h) | `usb-launch-wait` → `usb-launch-check` means the reader parked and aggregate USB checks passed. Other outcomes are `usb-launch-cancelled`, `usb-launch-timeout`, `usb-launch-unavailable`. The 2.5 s deadline applies only to waiting for the pause while frames advance. |
| Native preflight | `src/game/LaunchCheck.h` (`installed`), `TitleLauncher.cpp` (`inspect`, `launch`), `WiiDisplay.cpp` in the same directory | Check live `MCP_GetTitleInfo`, metadata, Wii GamePad support and `ACPAssignTitlePatch`. Wii selection releases the pause while the dialog is open, reacquires it and checks the record again. Keep the live check even with valid artwork. |
| Stop and transfer | `MainWindow::stopTitleLoader`, `src/game/Updates.cpp`, `src/game/GameDb.cpp`, `src/game/TitleLauncher.cpp` | `launch-stop` → `launch-stopped` brackets worker shutdown. Split settings flush, browser stop, updates stop, GameDb stop and `titleLoader.wait()`. Last-title/history writes and the native launch request still follow. |
| Return and teardown | `Application::procUI`, `MainWindow::releaseVideo`, `resumeVideo`, `verifyResumeIdentity`, `src/system/RenderThread.h`, `MenuAudio.cpp`, `MenuMusic.cpp` | Distinguish `foreground-restored` in the same process from a new `boot`. Check `handoff-returned` if workers were already stopped. `render-stopped` follows window/video destruction. Controller destruction, audio shutdown and `ProcUIShutdown` still follow in `~Application`. Look for the separate debug line `Main application stopped`. |
| Identity and fallback | `src/game/Accounts.cpp`, `src/menu/ProfileHandoff.h`, `src/system/BootTrace.h`, `StartupHealth.h`, `StartupFile.h`, `MenuFallback.h`, `helper_plugin/src/main.cpp`, `helper_plugin/src/RestoreMenu.h` | Separate automatic startup markers from the one-shot original-menu restore request. A user change is handed to the native menu. Confirm identity before showing personal data. |

## Reproduce the tests

Run from the candidate worktree with Bash, Python 3, Clang and sanitizer runtimes. The host tests use in-memory Wii U services. The last command additionally needs a matching production pair built in the [Wii U toolchain](../.github/workflows/build.yml).

```sh
cd ../launchiine-candidate
CXX=clang++ tests/run.sh launch
CXX=clang++ tests/run.sh boundary
CXX=clang++ tests/run.sh threaded
CXX=clang++ tests/run.sh all
python3 -B -m unittest discover -s tests -p 'test_*.py'
CXX=clang++ tests/run.sh player_tools "$PWD/men.rpx" "$PWD/helper_plugin/launchiine_helper.wps"
```

- **Host results at 5ac1af0** — 40 ASan/UBSan groups, seven TSan groups and 80 Python tests passed. See `tests/launch.cpp` (128 mixed handoffs and refusal/retry), `tests/threaded.cpp` (stalled reader and 100 rapid resume/pause cycles), `tests/boundary.cpp` (299 through 1,000), `tests/transitions.cpp`, `tests/accounts.cpp`, `tests/audio.cpp` and `tests/restore.cpp`. Host stubs cannot exercise Wii U scheduling or a wedged device.
- **Prior fault injection** — with seven internal and 174 synthetic USB titles, dropping USB records after a few successful reads reduced subsequent cold icon attempts from 1,179 to zero in #29. When titles stayed listed, #29 still made 1,189 failed cold attempts or 169 warm attempts. #30 stopped after the first explicit media error in either case. These counts describe an injected fault over eleven scans. The physical trace contains no such error marker.
- **Cemu 2.6** — use the [isolated profile instructions](https://github.com/Victor-Villacis/launchiine/blob/5ac1af03c4619c0b104f5270dfb4fa637051f9d0/docs/cemu.md). Keep test RPXs off the console. Build `make CEMU_USB=1` and `make CEMU_LIFECYCLE=1` separately. Use `tests/cemu.py prepare` and `verify` with matching options. `tests/CemuUsb.h` simulated appearance, loss, duplicates, recovery and the pause handshake over five snapshots with 181 titles cold/warm and 317 cold. `tests/CemuLifecycle.h` exercised three foreground restores per mode via `SYSSwitchToEManual`. The six simulated restores passed. This is a different path from closing an actual game and starting a fresh menu process.
- **Timing samples** — private replay of 181 library entries with 196 accepted cached icons and names, no game executables. Classic first interactive grid was 1.894 s then 1.752 s. Fast was 1.173 s then 0.968 s. Fast deferred 160 textures, skipped the fade and delayed music. Separate short lifecycle samples showed about 60 FPS idle/navigation, 54.7–56.6 FPS in dialogs and a frame as long as 116 ms. Host audio was muted. These observations cannot predict physical USB readiness, audible glitches or console frame rate. The private replay and local fault harness are not distributed here. Use synthetic fixtures for portable tests.

## Independent leads to pursue

These are hypotheses. Start with a falsifiable test before adding another delay.

1. **Account for the gaps between markers.** In a diagnostic build, bracket the render thread join, GPU fence, each worker stop, audio teardown, ProcUI shutdown, pointer allocation, VSync and async dispatch. Capture the first worker instruction and time spent in MCP/ACP/FS calls. Use a monotonic clock, per-session sequence numbers and a bounded in-memory buffer or existing debug output. Keep `BootTrace` on its owning thread. Avoid per-frame SD writes. Compare a trace-disabled control for timing effects.
2. **Check storage identity at both boundaries.** `isUsbLocation` in `src/game/GameList.h` accepts a USB path **or** `indexedDevice` starting with `usb`. `TitleLauncher::inspect` compares only path prefixes and skips the comparison when the cached path is empty. The local record stub in `tests/launch.cpp` lacks `indexedDevice`. Add empty, contradictory and indexed-only records plus a duplicate ID that moves between internal and USB. Confirm there is no unpaused USB operation. Also drop just the selected ID while other USB titles remain. The aggregate count can stay positive. Require the live check to reject a missing or changed target.
3. **Separate pause from shutdown.** Inject slow and non-returning operations independently in icon reads, name lookup, title listing, preflight, patch assignment and worker joins. While paused, exercise HOME, cancellation, rapid retry, Wii display confirmation and foreground loss. Verify no delayed launch, no join while holding a lock needed by the loader and no UI access after destruction. A pause timeout does not bound a synchronous native call.
4. **Control other work.** Compare full and warm caches, discovery with metadata deferred, badges off, audio off and Fast startup one variable at a time. Check `src/menu/PlayerMenus.cpp` and `LibraryMenus.cpp` for extra dashboard or status reads. Explore plugin interactions only after a repeatable baseline and with approval. The quiet recovery path changes several variables at once.

## Next physical trial, only after approval

1. Use a reviewed, checked production pair with verified hashes and a tested original-menu fallback. Keep the console, user, cable, powered drive, network and plugin configuration fixed. Record the build and whether startup is quiet, ordinary or Fast. Avoid changing accounts during the launch test.
2. If starting in quiet recovery, wait 30 seconds before **Continue with active user**. Watch for errors before Continue. Observe **ZL → Library and layout → USB status** through three minutes after discovery begins. Select **Show latest scan** to refresh the snapshot. This reads existing results without forcing a new scan. Record scan count, latest USB count, distinct games, first usable grid and when icons settle. A scan snapshot is different from a live media test.
3. If stable, shut down normally and restart. Test a known working title after discovery settles. Try HOME → Resume, save, then HOME → Close Software. Record whether the next event is a new boot or a foreground restore. Repeat with the affected Virtual Console title. Only after stable late launches, compare an early launch on a separate run. Leave user switching for a separate final trial.
4. **Stop on the first freeze, USB warning, unexpected user, missing saves or storage prompt.** Note exact code, last screen, time from boot, audio, input response and whether the game had actually opened. Do not disconnect powered storage or accept a format prompt. After full shutdown preserve the new trace before another attempt. The original menu with the override disabled was the successful control.
5. Report the earliest divergent event against a matched control, the exact source and binary hashes, and a regression test that fails before the proposed change and passes afterward. State what still needs real hardware. Keep private data local.

## Original stage trace

The following block contains only the SD trace's phase labels. Sessions 1–7 belong to #28. Sessions 8–16 are #30 starts 1–9. The #30 incomplete starts are therefore **global sessions 12 and 16**. With LF endings including the final LF, the block is 2,663 bytes and has SHA-256 `3f753c29c7b47c60b5f4dcc089f3092e98bc581b66253ba8a33537eaceb05ff2`.

<details>
<summary>Show all 16 sessions in recorded order</summary>

```text
launchiine trace v1
boot
recovery
audio-off
process-init
window-init
boot
recovery
audio-off
process-init
window-init
first-frame
library-scan
library-details
grid-interactive
startup-complete
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
boot
preferences
audio-setup
process-init
window-init
boot
recovery
audio-off
process-init
window-init
first-frame
library-scan
library-details
boot
recovery
audio-off
process-init
window-init
first-frame
library-scan
library-details
grid-interactive
startup-complete
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
library-details
startup-complete
boot
recovery
audio-off
process-init
window-init
view-init
recovery-prompt
first-frame
library-start
library-scan
usb-no-games
grid-interactive
library-details
usb-games-listed
startup-complete
foreground-release
boot
preferences
audio-setup
process-init
window-init
library-start
view-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
usb-games-listed
library-details
startup-complete
foreground-release
foreground-restored
picker-read
picker-ready
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
library-start
view-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
usb-games-listed
library-details
startup-complete
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
library-start
view-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
usb-games-listed
library-details
startup-complete
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
library-start
boot
preferences
audio-setup
process-init
window-init
library-start
view-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
usb-games-listed
library-details
startup-complete
foreground-release
foreground-restored
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
library-start
view-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
usb-games-listed
library-details
startup-complete
foreground-release
exit-begin
render-stopped
boot
preferences
audio-setup
process-init
window-init
library-start
view-init
user-tile
check-startup-user
first-frame
library-scan
grid-interactive
usb-games-listed
foreground-release
exit-begin
startup-complete
render-stopped
boot
preferences
audio-setup
process-init
window-init
library-start
```

</details>
