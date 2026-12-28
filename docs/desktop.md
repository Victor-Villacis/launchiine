# Launchiine desktop beta

The desktop lives in Aroma's existing menu slot. No system title, USB format, system user default or game save needs to change. Test a matched menu and helper on reversible media only after a successful build. Keep a known working menu pair available on a computer.

## Getting back to a game

1. Let Aroma open the **Wii U Menu**. Keep Nintendo's usual account selection. In **ZL → Library and layout → Dashboard and profiles**, choose Classic, Covers or Rows. **Use my own library** separates settings for the current Wii U user.
2. Optional. In **ZR → Menu preferences**, enable **Fast startup (next boot)**. On the next start the launcher skips the initial grid fade, shows the grid before starting enabled menu audio and defers offscreen game icons. An account chooser or empty library can delay audio for 120 frames. Turning both sound settings off skips initialization entirely. The game supplies its own audio.
3. Start a known working game. Save in the game, press HOME and close it normally. A normal menu request goes through Aroma again. Quick Start, direct title launches, Wii mode and a one-time original-menu handoff can take a different route.
4. The last requested title supplies the focus. Its current folder, page and slot are resolved from live IDs so a changed USB inventory cannot land on an old numerical slot. With a personal library this uses Recent and respects history being off. A shared library uses its separate last-title hint. A pinned search takes priority. If the drive is late, moving or opening a menu gives the player control and cancels automatic refocusing. An automatic change to a different selection gets a frame to draw before accepting confirmation.
5. Open [Continue Playing](continue-playing.md) with ZR, or choose Previous game or Favorites. Use Start after checking the game. The launcher never suspends multiple games, closes running software on your behalf, or launches the first cached title on its own.

Highlighting a different game and shutting the console down does not save a new selection. An unsaved search, a submenu, page animation, and an exact duplicate placement in two dashboard rows are transient. Saving an arbitrary cursor every frame would add idle writes and could overwrite the preferred game while its drive is waking up.

## Decisions from the integration review

| Interface | Decision |
| --- | --- |
| [EnvironmentLoader](https://github.com/wiiu-env/EnvironmentLoader) and [AutobootModule](https://github.com/wiiu-env/AutobootModule#usage) | Keep existing defaults. X opens environment selection and + opens the boot selector during the corresponding stage. The target remains Wii U Menu. Neither selector is a Launchiine recovery program. |
| [Original Launchiine](https://github.com/wiiu-env/launchiine) and [community continuation](https://github.com/vbarros22/launchiine) | Retain the SD menu entry point and the dual-screen layout. The fork handles discovery, account choice, navigation and failover locally. No additional payload or replacement OS. |
| [Homebrew on Menu](https://github.com/wiiu-env/homebrew_on_menu_plugin) | Consume the virtual titles supplied by Aroma. Scanning the same apps separately would create duplicates and bypass the plugin's metadata rules. |
| [Wii U Plugin System](https://github.com/wiiu-env/WiiUPluginSystem) | Keep the existing small helper for original-menu restoration. Pair and remap through the existing controller stack. Never patch other applications or load arbitrary plugin code inside the desktop. |
| [Native launches](https://github.com/devkitPro/wut/blob/master/include/sysapp/launch.h) and [system applets](https://github.com/devkitPro/wut/blob/master/include/sysapp/switch.h) | Use the existing title and applet routes. [System apps](system-integration.md) adds regional Settings handoffs and guides. Leave account creation, updates, Data Management, HOME lifecycle and permissions to Nintendo. |
| [Cemu MCP](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/coreinit/coreinit_MCP.cpp#L258-L294) | Use a separate executable to simulate delayed USB snapshots. Unmodified Cemu does not exercise a real powered enclosure, cable, Wii U filesystem or drive timing. |

## Startup and steady state

* The title worker starts alongside control construction. Only its immutable results cross into the UI. It reads MCP before exposing an entry. Name and icon caches can supply details on that live list. This avoids showing stale software from an unplugged drive. The existing launch checks still run before system handoff. Successful discovery says nothing about licenses or game integrity.
* Fast mode consumes at most 48 queued events per pass. Selected and visible game icons share a budget of three texture attempts per render pass. Only the render thread calls the GPU. Once the visible set has settled, unchanged selections do no further icon uploads. New titles and viewport changes invalidate that decision. Standard startup keeps the existing eager icon schedule.
* Deferred input is capped at 8,192 entries and 64 MiB of logical TGA slices. Overflow uses the normal per-frame budget. Warm slices can keep a complete LIC1 cache allocation alive until the last reference is gone. Visited icon textures persist until menu teardown. Covers have a separate cache. The slice limit is **not** a total RAM or VRAM bound. Long sessions visiting every page remain a hardware test.
* Audio is initialized on the owning thread after VSync in fast mode. The log reports its cost independently. A decoder or slow user file can still pause the next frame. Use the frame interval view as well as before-VSync timing. Neither establishes physical input-to-photon latency or display FPS.
* The first background and heading come from the selected theme. Custom menu music and sound effects already support user files. A mandatory branding movie, automatic startup sound and extra per-game background decodes were left out to protect start time and avoid surprise audio. The second display uses existing per-title cover and metadata. [Later arrivals](continue-playing.md) describes discovery order because a late mount cannot establish an installation date.

## Hardware acceptance

- Compare five cold starts and five returns from a saved game in each mode with the same account, display, drive and theme. Time power-on separately from the launcher's first frame. Record first interaction, USB arrival, details readiness and any audio hitch.
- Check an existing folder on a late drive and a pinned search. Try a second run with early D-pad input. Selection must stay under player control. Verify B cancels the carousel without a launch and simultaneous directions do nothing.
- Exercise one installed game, Wii software, homebrew and a game with parental controls. Verify save continuity, regional Settings, TV swap, controller prompts, audible output, HOME close and both users. Check [system integrations](system-integration.md).
- Run a short idle test, then visit the full library. Compare before-VSync work, frame intervals, allocated textures, upload counts and USB status in Diagnostics. Measure actual memory on hardware. Do not infer memory bandwidth from the emulator process's RSS.
- Check [recovery](recovery.md) and the original-menu handoff on spare media. A menu that cannot execute cannot repair itself. Preserve the working pair and the original menu route before testing updates.
