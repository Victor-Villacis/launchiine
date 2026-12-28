# Testing delayed USB titles

[Issue #4](https://github.com/vbarros22/launchiine/issues/4) records a partial startup with 340 menu titles out of 380 records. A later start listed 409 menu titles out of 508 records. Both lists included 16 homebrew entries. A library can be incomplete even when the count is above 300.

## How the fix works

The loader reads a full list immediately and again at 2, 4, 8, 15, 30, 60, 90, 120, 150 and 180 seconds from startup. Slow reads or a pause can delay a check. Missed checks are coalesced. The list is read even if the raw count stayed constant, as the set of IDs can change independently of the count. A launch or shutdown stops the worker without waiting for the three minutes to expire.

The worker keeps the first entry for each title ID for the life of this menu session. The render thread receives list changes before updates to the new entries. A short snapshot cannot delete another game's cached name, icon or saved folder assignment. Uninstalled titles may retain cache entries. Cache entries alone cannot create menu icons.

This is startup discovery only. It does not mount a drive, handle hot removal or change the original Wii U Menu. A title that first appears after the last scan needs another menu launch. A game discovered after the initial online lookup may need another launch for optional descriptions or update badges.

## Host checks

From a checkout with Bash and a C++17 compiler supporting sanitizers, run

```sh
CXX=clang++ tests/run.sh
CXX=clang++ tests/run.sh threaded
```

The first command compiles the production loader with simulated MCP, metadata, graphics and storage calls. It checks the two counts above, cold and warm caches, failed reads, a stable count with changing IDs, missing storage, duplicates, cancellation and libraries up to 700 entries. The second runs a real loader thread against a deliberately slow event consumer under ThreadSanitizer. Both use synthetic titles and virtual time. They cannot verify drive electronics, GPU memory, real frame timing or launch compatibility.

## Console checks before release

1. With the existing library unchanged, establish which USB games appear in the original menu. Identify a few known-working titles across the alphabet. Keep external power connected and leave the USB drive attached throughout each test.
2. Use a test SD setup with a known-good route back to the original menu. Start with the same games and user. Do not install more titles to diagnose a missing drive.
3. Observe three full cold boots. Record the first and final menu counts from the log, including any `Discovered` lines. If necessary wait up to three minutes. Compare the same title IDs across starts. The raw system count includes non-menu records.
4. While entries arrive, page through the grid, search for a known USB title, and open an existing folder. Check for duplicates, jumpy selection, lost folder assignments or blank icons. Verify access to the last page on a library already above 300 titles.
5. Start a known-working game while discovery is running and return with HOME. Repeat after discovery ends. Check that the helper can reopen the original menu and that existing folders survive a reboot.
6. If the menu hangs or regresses, power down fully before handling the SD. Rename the test `wiiu/environments/aroma/men.rpx` and remove the test helper from the active plugins folder. Restore any pre-existing versions. Leave games, saves and the USB filesystem alone.

When reporting a failure, include the app version, approximate USB startup time, initial and final counts, and whether the stock menu sees the same drive. Remove account names and device identifiers from logs.
