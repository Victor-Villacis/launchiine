# Roadmap

## Desktop beta

Test the [desktop changes](docs/desktop.md) on the same console before making them a daily default. The priority is startup and return safety, then smooth browsing. Compare the normal and optional fast paths, verify delayed folder selection, exercise [Continue Playing](docs/continue-playing.md), and try the [system guides](docs/system-integration.md). Include [manual recovery and preference fallback](docs/recovery.md) on spare media.

## Player dashboard beta

The first implementation of each item is on this branch. Work down the list on one paired menu and helper build. Start with the [USB baseline](docs/usb-startup.md#console-checks-before-release) and record the commit and controller used. Run the [player acceptance checks](docs/player-dashboard.md) before approving a release.

| Order | Build now | Check before release |
| --- | --- | --- |
| 1 | Personal libraries tied to Wii U accounts | Switch between two accounts. Recover the original shared favorites and confirm independent settings after restart. |
| 2 | Ranked search across installed platforms and storage | Check initials, editing, filter and sort changes, pinned searches and focus during delayed USB discovery. Test injects and homebrew. |
| 3 | Classic and Covers layouts | Keep focus across layout and screen changes. Browse past 300 and check missing artwork. |
| 4 | Horizontal Rows with Favorites, Recent and Library collections | Change the first row. Check empty rows, folder navigation and touch on both displays. |
| 5 | Read-only playtime, play counts and a top ten | Compare with the console's activity records for the current user. Check the unavailable state. |
| 6 | System dashboard | Compare counts before and after USB discovery. Compare the plugin list with the files on the card. |
| 7 | Controller Center and physical button names | Pair, switch controllers, test remaps and reconnect. Keep a GamePad available. |
| 8 | Startup recovery | In a disposable emulator profile simulate two unfinished starts. Confirm safe defaults and then a normal start. |
| 9 | Matched menu and helper updates | Check cancellation, damaged packages, failure rollback and manual restoration on separate test media. |

All four themes now include search controls and optional Atkinson Hyperlegible text. Include the [readability checks](docs/player-dashboard.md#search-and-readability-checks) in the first hardware trial. Compare settled Covers frame times with the same library, display, controller and theme.

## After the first hardware trial

- Consider user-named collections, separate folder arrangements and additional emulator indexes after the installed-library tests pass.
- Compare active Bloopair mappings on hardware before expanding support beyond the tested interface. Keep pairing and remapping in their existing tools.
- Evaluate direct release discovery on the console after establishing a trusted verification path and testing offline behavior. This beta uses computer staging and explicit on-console approval.
- Use the original menu for game updates and account creation or default changes. These need separate system interfaces and tests.

## Done in v0.4
- **Custom font** – `sd:/wiiu/launchiine/font.ttf` instead of the built-in one.
- **Dark theme** – chosen in the ZL menu and remembered.

## Ready for console validation

- Use **ZR** or **ZL → Quick menu** for favorites, recent launches, page jumps and search. Game update checks now live under **Library and layout**.
- Switch controller hints, music, effects, grid motion and recent history in **Menu preferences**. Tap a visible hint or a page dot on the active grid.
- Shared icon geometry, lower startup memory use, background catalog streaming and foreground recovery.
- Frame timing, cover activity and USB startup diagnostics. Follow the [hardware checklist](docs/usb-startup.md#diagnostics-on-the-console).
- Midnight and Retro 90s artwork, four-way theme picker and sample grid and game details.
- Single launch decision for Wii-mode injects with retry diagnostics.
- Saved icon order, optional storage groups, USB scan status and system app shortcuts.
- Game patch comparisons and user management guides with original-menu handoff.

## To check
- **More than 300 titles** — host navigation tests reach 700 entries. Verify the last page and return from a known-working title on hardware with a large library.
- **Direct game update installation** needs a verified system download interface, free-space and target checks, cancellation and failure recovery on hardware. The current launcher offers version checks and system navigation. Keep profile creation and default changes in the system UI.
- **Covers for games GameTDB doesn't have** (homebrew, some injects) – e.g. SteamGridDB, which needs an API key per user and HTTPS.

## Maybe
- Offer the improvements to Maschell's original launchiine.
