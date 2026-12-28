# Recovering Launchiine

**Keep the original Wii U Menu available.** Launchiine runs after Aroma has started. A bad or missing executable, a failed plugin, a broken SD card or an early loader failure can prevent this code from running. Keep a known working copy of the matching menu and helper off the card. Disable both Launchiine components while powered off to return to the regular Aroma menu path. Never overwrite system titles.

## Starting with minimal preferences

* To request recovery before the desktop loads, put a file named `safe-mode.txt` in `sd:/wiiu/launchiine/`. The entire file must be the ASCII text `launchiine safe v1` followed by one LF newline. No BOM, spaces after the text or CRLF. Leave it in place to keep starting in recovery. Remove only this file to stop requesting recovery.
* Automatic recovery uses two exclusive startup markers in that directory. Two unfinished starts trigger recovery on the next start. A successful scan and 120 rendered frames, or a normal exit after rendering, retire recognized markers. Manual mode leaves those markers alone. An unwritable directory can prevent automatic detection.
* Choose **Continue in recovery mode** for Classic with optional resources and audio disabled, or **Original Wii U Menu** for the helper route. Normal user selection still applies. Recovery preserves the saved settings. A missing helper limits what the on-screen route can do.

## Recovering a preference file

Quick settings are scoped to the active shared or personal directory. Launchiine verifies the staged bytes, rechecks the current file and retains one readable revision in `quick-settings.prev` where possible. It reads that revision if a rename was interrupted. An unreadable or malformed primary with a valid previous copy opens read-only. Inspect both files with the console powered off before removing a damaged primary. A newer, unrecognized format may simply require the newer launcher.

Privacy changes such as clearing history can discard the previous revision. The journal is limited to quick settings. It cannot guarantee FAT power-loss durability, restore missing saves or repair files outside this directory. A partial staged file is never treated as committed. Do not remove unknown files to force a save.
