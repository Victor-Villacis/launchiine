# Roadmap

The next milestone is a hardware trial with the paired menu and helper.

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
- **Direct update installation** needs a verified system download interface, free-space and target checks, cancellation and failure recovery on hardware. The current launcher offers version checks and system navigation. Keep profile creation and default changes in the system UI.
- **Covers for games GameTDB doesn't have** (homebrew, some injects) – e.g. SteamGridDB, which needs an API key per user and HTTPS.

## Maybe
- Offer the improvements to Maschell's original launchiine.
