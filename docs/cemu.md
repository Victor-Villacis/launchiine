# Test the menu in Cemu

Use [Cemu 2.6](https://github.com/cemu-project/Cemu/releases/tag/v2.6) to exercise a built menu with a synthetic library. The test creates numbered icons, XML metadata and an empty content directory per entry. It needs no games, console files, private exports or physical SD card. The entries have no executables. Do not try to launch them.

## Prepare a separate profile

Use Python 3.9 or later and a writable local directory. From the repository root, supply the path to a built menu and a new output folder. The script refuses to modify an existing folder.

```sh
python3 -B tests/test_cemu.py
python3 tests/cemu.py prepare "$HOME/Launchiine-test-317" --rpx ./men.rpx
```

1. Use a separate copy of Cemu with [portable mode support](https://github.com/cemu-project/Cemu/blob/v2.6/src/gui/CemuApp.cpp). On macOS put the copy of `Cemu.app` inside the new folder alongside `portable` and `launch`. Keep your normal Cemu app and profile separate.
2. Use an offline test environment. The script disables emulator update checks and Discord presence, but it does not block network access. The menu can still try to fetch version lists and GameTDB records. The offline test expects these requests to fail.
3. Launch the wrapped executable from that copy. For macOS use the commands below. Confirm that the MLC path and log are inside the test directory. Stop if Cemu uses a different profile. Other platforms need a portable build with the same folder layout.

```sh
trial="$HOME/Launchiine-test-317"
"$trial/Cemu.app/Contents/MacOS/Cemu" -m "$trial/portable/mlc01" -g "$trial/launch/code/men.rpx"
```

The wrapper gives the original RPX a synthetic title ID and a [Cemu profile](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/GameProfile/GameProfile.cpp) with the single-core recompiler. The wrapper is excluded from the grid. The test also enables the hint strip and seeds the last selection. The default test starts without the audio engine. Normal Wii U builds start with menu music and effects on.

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

## Check results

Allow at least three scans and wait for the icons to load. Confirm the last page shows **316** and **317** and the TV details show **Fixture 317**. Close Cemu and check the log and caches.

```sh
python3 tests/cemu.py verify "$trial"
```

Run the same profile again to check a warm launch. Verify each run before opening Cemu again because it replaces its log. For other cases, pass matching `--count` and `--theme` to both commands. Counts range from 1 through 999. For example, use `--count 301 --theme retro90s` in a fresh directory to test the first entry past the original limit.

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
# Start the wrapped title in the isolated Cemu copy. Wait for the recovery screen and at least 120 frames. Close Cemu.
python3 tests/cemu.py verify "$trial" --layout rows --count 315 --audio both --recovery
# Launch again with the same profile, check the Rows view, then close Cemu.
python3 tests/cemu.py verify "$trial" --layout rows --count 315 --audio both
```

A recovery pass checks that the console selected Classic, suppressed audio and cleared both markers without changing the prepared preferences or theme. The second pass checks normal startup. Leave the original-menu shortcut for the physical console.

## What still needs a Wii U

[Cemu builds a virtual title list](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/IOSU/legacy/iosu_mcp.cpp#L27-L86) and reports its entries as internal storage. Its [device implementation](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/coreinit/coreinit_MCP.cpp#L283-L322) omits Wii U USB storage. The emulator also lacks some controller, account and network calls. A Cemu pass says nothing about the real drive, licenses, Aroma boot, plugin restoration, game handoff, console audio or device frame rates. Run the [physical console checks](usb-startup.md#console-checks-before-release) before release.
