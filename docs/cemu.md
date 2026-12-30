# Test the menu in Cemu

Use [Cemu 2.6](https://github.com/cemu-project/Cemu/releases/tag/v2.6) to exercise a built menu with a synthetic library. The test creates numbered icons, XML metadata and an empty content directory per entry. It needs no games, console files, private exports or physical SD card. The entries have no executables. Do not try to launch them.

## Prepare a separate profile

Use Python 3.9 or later and a writable local directory. From the repository root, supply the path to a built menu and a new output folder. The script refuses to modify an existing folder.

```sh
python3 -B tests/test_cemu.py
python3 tests/cemu.py prepare "$HOME/Launchiine-test-317" --rpx ./men.rpx
```

For timing comparisons, add `--single-window` to prepare and verify if opening both host windows causes long pauses. This changes only the disposable profile's `open_pad` setting. The launcher still renders both surfaces. Keep the host window count the same when comparing builds. Repeat with the default profile to inspect the actual TV and GamePad views together.

1. Use a separate copy of Cemu with [portable mode support](https://github.com/cemu-project/Cemu/blob/v2.6/src/gui/CemuApp.cpp). On macOS put the copy of `Cemu.app` inside the new folder alongside `portable` and `launch`. Keep your normal Cemu app and profile separate.
2. Use an offline test environment. The script disables emulator update checks and Discord presence, but it does not block network access. The menu can still try to fetch version lists and GameTDB records. The offline test expects these requests to fail.
3. Launch the wrapped executable from that copy. For macOS use the commands below. Confirm that the MLC path and log are inside the test directory. Stop if Cemu uses a different profile. Other platforms need a portable build with the same folder layout.

```sh
trial="$HOME/Launchiine-test-317"
"$trial/Cemu.app/Contents/MacOS/Cemu" -m "$trial/portable/mlc01" -g "$trial/launch/code/men.rpx"
```

The wrapper gives the original RPX a synthetic title ID and a [Cemu profile](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/GameProfile/GameProfile.cpp) with the single-core recompiler. The wrapper is excluded from the grid. The test also enables the hint strip and seeds the last selection. The default test starts without the audio engine. Normal Wii U builds start with menu music and effects on.

## Offline library workload

Use a separate fresh profile for this opt-in test. Only the instrumented build has a driver. It requires the synthetic wrapper ID and `cemu-library.test` marker. Keep it off consoles and out of release packages.

Build a [private index](library-builder.md) with at least six installer entries for paging. The edition test uses the US Wii U record `AMKE01` with its 2014 release year, four local players, racing genre and Nintendo publisher. The script copies the index and adds generated covers, an emulator index and an inert seven-byte file. Fixture 013 carries a synthetic digital Super NES product code. The fixture contains no installer directories. If the index includes private inventory names, keep the entire profile local.

```sh
make -j4 CEMU_LIBRARY=1
trial="$HOME/Launchiine-library-300"
python3 -B tests/cemu.py prepare "$trial" --rpx ./cemu-library.rpx \
    --library-index "$HOME/Downloads/library-v1.tsv" --count 300 --fast --audio both
# Add a separate portable Cemu copy and block network access as described above.
"$trial/Cemu.app/Contents/MacOS/Cemu" -m "$trial/portable/mlc01" -g "$trial/launch/code/men.rpx"
python3 -B tests/verify_library.py "$trial/portable/log.txt" --shelves
```

Add `--full --count 300` on the verifier for the reference snapshot with 13,039 rows, 139 installers and 300 additional synthetic games. Adjust `--count` for the target library size. Repeat in fresh folders with 500 and 1,000 synthetic titles. At 1,000 titles the fixture adds 9,998 metadata-only rows. Confirm the log reports `Emulator index entries=10001` for the 10,000 file entries plus one installed game. To compare repeat opens, relaunch the same portable profile after the first successful run and preserve each log separately. A run must begin with an empty wishlist. A successful run removes the wish it added.

The test drives bound menu actions and supplies deterministic queries directly. It exercises all three scopes, paging, package absence, wishlist edits, a filtered jump, spelling correction, five combined facets, a local cover upload and cancellation. It checks that a live fixture offers Start and that offline entries cannot start. It never invokes a title launch or automates the software keyboard. The driver then checks platform and collection filters, platform fallback artwork, a missing file, the installed Virtual Console route, profile cancellation and the Aroma control guide. These checks run after the search frame sample. Cemu has no live Aroma plugin backend or actual emulator app in this profile. The driver then visits the full-screen Library, checks the second page of installed games, opens **SD emulators → NES**, checks file details and returns through each level to the unchanged Classic grid. It verifies that each page was drawn and that cursor position, selection and order survive the trip. The 1,000-title fixture fills the file index, so the driver selects a known imported file there. Other counts use an inert file from the native directory.

Look for **Shelf screen=grid-back** and **Shelf frames** near the end of the log. That rolling 300-frame sample covers the return trip, including the details dialog. It is separate from the search sample. Averages include host scheduling and VSync. Real pointer targeting, release timing and game handoffs still need console tests. The driver requests a clean RPX exit.

`Offline index` measures reading, parsing and binding on the worker. `Universal results` measures each worker search in microseconds. Neither includes waiting for the next display frame. `Search frames` reports the most recent 300 frame intervals and the 95th percentile of CPU work. Include outliers and distinguish initial JIT compilation, later runs and console testing. For the ordinary build, continue using `tests/cemu.py verify`, which rejects this workload.

## Search and typefaces

Pass the same options to prepare and verify. This example starts a filtered Covers view with a set of numbered posters. Use the separate Cemu copy and launch steps above in the new directory.

```sh
trial="$HOME/Launchiine-search-315"
options=(--layout covers --theme midnight --count 315 --audio both --pin "@wiiu Fixture 3" --typeface atkinson)
python3 -B tests/cemu.py prepare "$trial" --rpx ./men.rpx "${options[@]}"
# Run the wrapped menu, inspect both displays and close Cemu after at least three scans.
python3 -B tests/cemu.py verify "$trial" "${options[@]}"
```

The verifier checks the saved preferences, selected font in the log, scans and icon bytes. Inspect the actual controls, focus and posters visually. Expect Fixture 300 as the first match once names load. For an empty state use a fresh folder with `--pin NoSuchTitle`. The other typeface options are `automatic` and `classic`. With `--recovery` expect the original font, a Classic grid and no search strip until the next normal start.

## Start on the TV and repeat with a warm cache

Use the Covers example above with a fresh directory and add `--grid-on-tv` to both prepare and verify. Check for the library on the TV and the selected poster and details on the GamePad. Launch the wrapped RPX a second time using the same profile. Verify again with the same arguments. Confirm that the log reports 315 cached icons, zero rejected records, a shared byte count and the menu's first-frame and first-scan times. Check that both displays agree on the selected result.

Cold and warm describe the generated menu cache. Cemu's own shader cache, host scheduling and startup time are independent. Never infer real USB startup time from these measurements. Use the [console checklist](usb-startup.md#system-shortcuts-and-switching) for physical controls and game launches.

## Measure frame pacing and foreground returns

Build with `make CEMU_LIFECYCLE=1` in the development toolchain. This produces `cemu-lifecycle.rpx` with its own object directory. It cannot be built with a release tag or another workload. Keep it in an isolated emulator profile. Never distribute it as the menu. For a fresh test directory, run the following from the repository root.

```sh
trial="$HOME/Launchiine-lifecycle-181"
options=(--lifecycle --count 181 --layout classic --fast --audio both)
python3 -B tests/cemu.py prepare "$trial" --rpx ./cemu-lifecycle.rpx "${options[@]}"
# Add a separate portable Cemu copy and use the offline launch procedure above.
# Wait for the test RPX to exit before stopping the emulator.
python3 -B tests/cemu.py verify "$trial" "${options[@]}"
# Run the same RPX again with the same profile, then verify the warm cache.
python3 -B tests/cemu.py verify "$trial" "${options[@]}" --warm
```

Use 30–1,000 Classic or Covers entries. Add `--plaza companion --motion` to the options array for an animated TV plaza. Other values are `off`, `background`, `both` and `gallery`. Use the same options to prepare and verify. The gallery profile supplies numbered posters.

For the plaza use `--plaza both --residents heroes --motion` or replace `heroes` with `mixed`. The lifecycle driver opens Plaza setup and its Scene submenu, checks the saved choices and backs out without modifying preferences. Use `--world market`, `--world sky`, `--world night` or `--world courtyard` on both prepare and verify to test an explicit override. By default a companion plaza follows an LPR2 or compressed LPR3 pack, including its still flag. Try a pack with a different scene to check override priority. For `--residents custom`, put a [local pack](plaza.md#build-a-custom-pack-on-a-computer) under `portable/sdcard/wiiu/launchiine/residents.lpr` in the temporary profile before opening Cemu. To test missing or damaged artwork, use `--expect-pack-fallback` as well. Validation requires the corresponding ready or fallback log. Recovery must skip the custom pack entirely. Check both displays visually. The [plaza guide](plaza.md) explains the portrait fallback. The driver samples 60 idle intervals, 60 while navigating and 80 while opening and closing Quick menu and Settings. Each phase reports elapsed-time FPS, P95, peak, intervals over 20 ms and pre-VSync work. Compare repeated cold and warm runs on the same host. Short samples are sensitive to a single stall. The longer 999-title stress test also requires ten 300-interval samples.

[Cemu 2.6's manual switch](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/sysapp/sysapp.cpp#L627-L655) queues a simulated foreground transition. It exercises the menu's actual ProcUI handling three times, on the grid, in Quick menu and with a Wii Remote selection armed in a folder. The test checks that the selection, dialog and input guard survive. It then injects one missing-title refusal, checks Retry, presses Back, crosses both edges on three rows, cycles the three views, opens and cancels the view chooser, verifies the selection, swaps displays twice and checks that the old Remote confirmation was discarded. It injects matching, changed and unavailable identities, then simulates a return to an already stopped session and tries Back. A test widget counts draws on the TV and GamePad. The count must stop advancing during the account warning and the stopped-session prompt. The driver never switches a real user or chooses Restart menu. It exits through the normal render loop. The verifier requires both display enables after each release, stopped workers, completed application destruction and a zero process exit. It rejects duplicate voice frees, stalled audio shutdown and any unexpected launch preparation. Scripted presses enter the window directly. Run `tests/run.sh transitions`, `controllers`, `search_input`, `menu` and `restore` for host coverage of the sampler, dialogs, keyboard and helper files. Cemu does not measure audible output, physical input latency, native HOME or the OS decision after a real launch request.

The macOS Cemu 2.6 build can abort during a direct switch from a second test RPX before the menu executes. If the stack shows `OSLauncherThread → gui_notifyGameLoaded → MainWindow::RecreateMenu` with an AppKit main-thread exception, keep that result as a failed cross-title test. A separate process reopening the same profile checks persistence only. It cannot establish a smooth game-to-menu handoff.

## Exercise the audio callback

Use a fresh folder for each mode. Pass the same `--audio` option to both commands. Use `both` for the standard launcher settings, `music` or `effects` to isolate one path, or `off` to skip audio initialization.

```sh
trial="$HOME/Launchiine-audio-both"
python3 tests/cemu.py prepare "$trial" --rpx ./men.rpx --audio both
# Copy the portable Cemu app as above, run the wrapped title, then close it after three or more scans.
python3 tests/cemu.py verify "$trial" --audio both
```

Repeat the launch and verification at least twice to check for intermittent failures. Before the fix, Cemu on Apple silicon could run the AX callback during construction of libgui's sound handler and crash on a null pointer. The enabled tests require evidence of the requested assets and a completed mixer callback. A successful check with both channels off cannot substitute for an enabled run.

The test keeps Cemu's TV and GamePad volume at zero in every mode. It checks startup and callback execution. It cannot establish that the mix is audible, that a button produced the right effect or that a particular game outputs sound. For a listening check on Wii U, use [the console audio steps](usb-startup.md#quick-menu-checks-on-the-console).

### Verify music loops

Use the installable menu RPX in a fresh, idle profile. Leave the emulator in the foreground and avoid competing builds. Wait about a minute after startup for three complete loops. Repeat with `--audio music` in a second folder to isolate the background track.

```sh
trial="$HOME/Launchiine-loop-both"
options=(--count 30 --audio both --single-window --trace --grid-on-tv --fast)
python3 tests/cemu.py prepare "$trial" --rpx ./men.rpx "${options[@]}"
# Copy portable Cemu and run the wrapped title as above. Close after three Music wrap lines.
python3 tests/cemu.py verify "$trial" "${options[@]}" --music-loops 3
```

Each report checks the bundled track's 694,033 decoded frames, the signed step between samples before and after smoothing, and decoder errors. AX counts 4,096-frame buffer switches. The menu checks progress every 30 rendered frames and reports only after the voice passes the expected boundary. The verifier allows 12 extra buffers for reporting delay. A larger offset warrants another run on an idle host and investigation of scheduling or repeated buffers. These counters cannot prove uninterrupted speaker output.

The pinned libgui 20220109 decoder [uses a byte count to index 16-bit stereo samples](https://github.com/wiiu-env/libgui/blob/7895e052647f80bac355e1e45598df9a148615ea/source/sounds/SoundDecoder.cpp#L164-L203). The RPX wraps its C++ `SoundDecoder::Decode` entry to bound stereo reads and loop retries. It preserves the library's left-channel playback. The worker smooths only the bundled track and the optional report runs on the menu thread. Before changing libgui, verify the symbol, codec vtables, buffer sizes, resampling defaults and channel layout again. Run `tests/run.sh music` and the two emulator trials.

## Check results

Allow at least three scans and wait for the icons to load. Confirm the last page shows **316** and **317** and the TV details show **Fixture 317**. Close Cemu and check the log and caches.

```sh
python3 tests/cemu.py verify "$trial"
```

Run the same profile again to check a warm launch. Verify each run before opening Cemu again because it replaces its log. For other cases, pass matching `--count` and `--theme` to both commands. Counts range from 1 through 1,000. For example, use `--count 301 --theme retro90s` in a fresh directory to test the first entry past the original limit.

The verifier checks the startup settings, scan results, every name, ID and cached icon. It cannot see what was drawn. Inspect both screens separately. A preselected icon tests startup focus, not a controller press or game launch.

## Test the dashboard and recovery

Use fresh profiles. Follow the portable setup above after each prepare command and close the emulator before verifying. Check both displays. Allow time for shader compilation and background icon loading.

| Layout | Options for prepare and verify | Expected GamePad view |
| --- | --- | --- |
| Classic | `--count 317 --theme dark --layout classic --audio off` | Partial page with 316 and 317 |
| Rows | `--count 315 --theme midnight --layout rows --audio both` | Favorites 1–5, Recent 6–10 and Library 311–315 |
| Covers | `--count 315 --theme retro90s --layout covers --audio both` | Numbered posters 301–315 and a border around 315 |

For the recovery drill, prepare a separate Rows profile with the two simulated unfinished starts. The markers are written only in the new profile's virtual SD directory.

```sh
trial="$HOME/Launchiine-recovery"
python3 tests/cemu.py prepare "$trial" --rpx ./men.rpx --layout rows --count 315 --audio both --recovery
# Start the wrapped title in the isolated Cemu copy. Choose Continue with active user. Wait for the grid and at least 150 frames. Close Cemu.
python3 tests/cemu.py verify "$trial" --layout rows --count 315 --audio both --recovery
# Launch again with the same profile, check the Rows view, then close Cemu.
python3 tests/cemu.py verify "$trial" --layout rows --count 315 --audio both
```

To check the prompt on its own, create a separate fresh fixture with `--recovery --trace` or `--manual --trace`. Wait ten seconds at the prompt without input and close Cemu. Run the matching verify command with `--before-continue`. It checks the trace, markers, logs and absence of new name and icon caches. Use a fresh fixture for the normal confirmation test above.

A recovery pass checks that the console selected Classic, suppressed audio and cleared both markers without changing the prepared preferences or theme. The second pass checks normal startup. Leave the original-menu shortcut for the physical console.

## Desktop startup profiles

Keep the same flags for prepare and verify. Use separate portable directories for the normal and fast profiles. Compare `--count 300`, `--count 500` and `--count 1000` with `--layout classic --theme midnight --audio both`. Add `--fast` to request deferred icon creation. Wait for **Fast grid settled** twice, after 30 and 120 stable frames, and compare counts. Check **Menu first interactive grid** separately from the first frame and the first complete metadata batch. The diagnostic starts at Application construction, after emulator startup. Request `--warm` only on verification of the second run.

Pass `--trace` to both prepare and verify to check [SD startup logging](recovery.md#optional-startup-trace). Allow at least 150 frames after the scan and the first usable grid in a normal boot. The verifier reads only the latest boot. Before restarting, record the number of bytes in `portable/sdcard/wiiu/launchiine/boot-trace.txt` (zero if absent). For `verify --trace --warm`, pass that number to `--trace-after` so a full or read-only log cannot pass using an earlier startup. Test a previously saved display swap with `--grid-on-tv` on both commands. Recovery should leave the saved preference intact and start with the grid on the GamePad.

For a manual recovery test use `--manual --fast --layout rows --count 30 --audio both`. Verify the quiet Classic recovery view, intact settings and unchanged marker. Remove the fixture marker before testing a normal restart. `--recovery` exercises automatic detection instead. Neither simulation tests a missing executable.

## Stress the live menu

Use a separate portable profile as above, with the network blocked. The test build disables normal controller input and drives the menu directly on its render thread. **Never install or ship `cemu-stress.rpx`.** Its build directory and executable are separate from the ordinary `men.rpx`. A tagged build refuses this option.

```sh
make CEMU_STRESS=1
trial="$HOME/Launchiine-stress-999"
options=(--layout covers --theme midnight --count 999 --grid-on-tv --typeface atkinson --audio both --stress)
python3 -B tests/cemu.py prepare "$trial" --rpx cemu-stress.rpx "${options[@]}"
# Put a separate portable Cemu copy in the new folder and run the wrapped menu.
"$trial/Cemu.app/Contents/MacOS/Cemu" -m "$trial/portable/mlc01" -g "$trial/launch/code/men.rpx"
# Wait for Stress PASS in portable/log.txt before closing Cemu.
python3 -B tests/cemu.py verify "$trial" "${options[@]}"
```

The profile contains 999 distinct full-size icons and 999 synthetic covers. It exercises Continue Playing, opposing directions, the system dashboard and Diagnostics before the search trace. Keep the emulator in the foreground. This Mac can throttle background rendering severely. Completion depends on rendered frames, so use the log instead of a fixed timer. The driver poisons the video object's storage before construction, checks the synthetic wrapper and last selection, then runs a 192-frame probe followed by ten rounds of 300 rendered frames. The probe repeatedly visits titles 1, 15, 16, 299, 300, 301, 990 and 999. It checks empty results, a full-library A–Z switch, a right D-pad press, narrowing to one title and restoration after clearing an empty search. It separately checks that searching for `99` selects Fixture 990 by word rank, Fixture 099 by name, then Fixture 990 again. The 24 sort timings cover the dense search only. They include rescoring and focus updates, with drawing outside the timer.

During the ten rounds the driver sends GamePad X, ZL, ZR and B through the normal menu update path. Selection jumps and query changes use the launcher's own actions. It never presses Start, requests a handoff or simulates a physical controller or software keyboard.

The verifier checks CPU and startup evidence, all 24 measured sorts, 400 alternating screen changes, 40 dialog cycles, 200 jumps, 80 query changes, consistent focus, stable settled resource reference counts, more disk hits than the 48-cover capacity and every timing sample. It rejects a partial run even when every cached ID is present. The first opening includes decoding the panel. Compare subsequent opens separately. Each 300-frame window measures work before VSync, including the driver. Compare the 16,667 µs and 20,000 µs counts across windows. Keep P95 and P99 per window. Averaging percentiles does not recover a session percentile. The startup probe ages out of the ring before round one is sampled. Image counts cover resource manager references. Sound counts cover occupied effect slots, including custom effects. The music loop is separate. They cannot detect every possible leak in libgui, Cemu or a GPU driver.

## Repeat with the ordinary beta

Prepare a fresh profile with `men.rpx`, omitting `--stress`. Verify the first run, start again and add `--warm` **only** to the second verification. Check both screens manually. Normal verification rejects a stress executable, uncleared startup markers, missing display initialization and incomplete icon uploads. Warm verification additionally requires a complete accepted cache and no rewrites.

To exercise a damaged cache, prepare a fresh 301-title profile and use this command **before its first start**. Set `trial` to that disposable profile. It creates new, malformed records only and refuses to replace existing files.

```sh
python3 - "$trial" <<'PYTHON'
from pathlib import Path
import struct, sys
root = Path(sys.argv[1])
assert (root / "launch/code/men.rpx").is_file()
assert (root / "portable/mlc01/usr/title/00050000/fa00012d/meta/iconTex.tga").is_file()
prefs = root / "portable/sdcard/wiiu/launchiine"
with (prefs / "icons.bin").open("xb") as f:
    f.write(b"LIC1" + struct.pack(">QI", 0x00050000FA000001, 0xffffffff))
with (prefs / "names.txt").open("xb") as f:
    f.write(b"invalid\trow\n")
PYTHON
```

Look for one rejected icon and all 301 regenerated icons. Verify all names and IDs. Run a no-match search here to check the empty state independently of discovery.

## What still needs a Wii U

In the macOS test runs, Cemu 2.6 reported unsupported calls including `GX2SetTVEnable`, `GX2SetDRCEnable`, `WPADEnableURCC` and `WPADEnableWiiRemote`. The first-frame log verifies that the launcher reached the display requests. The captures verify what Cemu drew in each window. Check actual display power, controller pairing, foreground return and audio on the console.

[Cemu builds a virtual title list](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/IOSU/legacy/iosu_mcp.cpp#L27-L86) and reports its entries as internal storage. Its [device implementation](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/coreinit/coreinit_MCP.cpp#L283-L322) omits Wii U USB storage. The emulator also lacks some controller, account and network calls. A Cemu pass says nothing about the real drive, licenses, Aroma boot, plugin restoration, game handoff, console audio or device frame rates. Run the [physical console checks](usb-startup.md#console-checks-before-release) before release.

## Simulate USB discovery

[Cemu 2.6](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/coreinit/coreinit_MCP.cpp#L258-L294) omits USB storage from its device list. The **cemu-usb.rpx** build exercises the real picker and title loader by wrapping two MCP queries in this test executable only. Use the isolated offline Cemu setup above. Keep physical drives disconnected from the host. Never copy either test executable to a console.

```sh
make CEMU_USB=1
trial="$HOME/Launchiine-usb-181"
options=(--usb --count 181 --theme midnight --audio both)
python3 -B tests/cemu.py prepare "$trial" --rpx cemu-usb.rpx "${options[@]}"
```

Launch the synthetic wrapper in its own portable Cemu copy. Leave it in the foreground until the log reports **USB simulation PASS**. Wait for the fifth scan and the final details batch. Verify the run before restarting.

```sh
python3 -B tests/cemu.py verify "$trial" "${options[@]}"
# Run the same wrapper a second time, then verify without rebuilding the profile.
python3 -B tests/cemu.py verify "$trial" "${options[@]}" --warm
```

Repeat with a fresh directory and `--count 317`. Both profiles use real MLC fixture paths for the metadata and icons. The device query first reports no USB, then a device without a mount, then a mount. The title query delays external records, assigns their device field to USB and includes a duplicate. The fourth scan temporarily omits them all. The scanner must retain their IDs.

| Scan | USB titles listed | Unique USB titles retained | New tiles |
| --- | ---: | ---: | ---: |
| 1 | 0 | 0 | 7 internal |
| 2 | 0 | 0 | 0 |
| 3 | 174 | 174 | 174 |
| 4 | 0 | 174 | 0 |
| 5 and later, 181 profile | 174 | 174 | 0 |
| 5 and later, 317 profile | 310 | 310 | 136 on the fifth scan only |

The render-thread test checks the final USB mount state, `@console`, `@usb`, a single-title USB search and focus on the last tile. The Python verifier also checks the raw and deduplicated snapshots, settled textures and every cache record. The fixture has no game executables. It models the title list returned by the OS. It cannot measure disk capacity, device spin-up, WFS access, cable or enclosure behavior, physical bandwidth, licensing or title launch success. Follow the [physical USB test](usb-startup.md) for console validation.
