# Changing the library and menu

The loader discovers installed titles. The render thread owns visible state. A separate GameTDB worker resolves names and artwork. None of the three can make an installed title launchable simply by listing it.

## Where to make a change

| Concern | Production code | Host check |
| --- | --- | --- |
| Foreground lifecycle, frame samples, deferred deletion | [Application](../src/Application.cpp), [FrameMetrics](../src/utils/FrameMetrics.h), [RenderThread](../src/system/RenderThread.h), [AsyncExecutor](../src/utils/AsyncExecutor.cpp) | `runtime` |
| Menu audio startup and shutdown | [MenuAudio](../src/system/MenuAudio.cpp), [Sounds](../src/game/Sounds.cpp) | `audio`, `threaded`, [Cemu](cemu.md#exercise-the-audio-callback) |
| Embedded assets, shared icon mesh, filesystem writes | [filelist.sh](../filelist.sh), [GameIcon](../src/gui/GameIcon.cpp), [FileIO](../src/fs/FileIO.h) | `runtime`, `covers` |
| Late USB scans, title lifetime, events | [GameList](../src/game/GameList.cpp), [StartupScan](../src/game/StartupScan.h), [UsbStatus](../src/game/UsbStatus.h) | `startup`, `threaded` |
| Which title gets its name and icon next | [TitleLoadOrder](../src/game/TitleLoadOrder.h) | `startup` |
| Folder membership, sort order and search | [PickerIndex](../src/gui/PickerIndex.h), [GamePicker](../src/gui/GamePicker.h), [GridOrder](../src/game/GridOrder.cpp) | `picker`, `order` |
| Search field, scope, order and startup pins | [Search bar](../src/gui/SearchBar.cpp), [Search controls](../src/gui/SearchUi.h), [Search actions](../src/menu/SearchMenus.cpp), [Keyboard conversion](../src/menu/SearchInput.h) | `player_actions`, `search_input`, `picker`, `quick_settings` |
| Installed title IDs, catalog keys and adjacent pages | [TitleId](../src/game/TitleId.h), [TitleCatalog](../src/menu/TitleCatalog.cpp) | `library` |
| Offline collections, matching and metadata | [Index compiler](../tools/build_library.py), [OfflineLibrary](../src/game/OfflineLibrary.cpp), [LibraryBrowser](../src/menu/LibraryBrowser.cpp) | `universal`, [Cemu workload](cemu.md#offline-library-workload) |
| Search work, inventory checks and saved editions | [LibraryWorker](../src/game/LibraryWorker.h), [PackageCheck](../src/game/PackageCheck.h), [Wishlist](../src/game/Wishlist.cpp) | `library_worker`, `package_check`, `wishlist` |
| GameTDB matches, disk cache and worker | [GameDbMatch](../src/game/GameDbMatch.h), [GameDb](../src/game/GameDb.cpp) | `gamedb`, `catalog`, `threaded` |
| Cover priority, eviction, decoding | [CoverQueue](../src/game/CoverQueue.h), [GameDb](../src/game/GameDb.cpp) | `catalog`, `covers` |
| Dialog actions, GamePad and TV updates | [MenuActions](../src/menu/MenuActions.h), [ScreenElements](../src/menu/ScreenElements.h), [MainWindow](../src/menu/MainWindow.cpp), [LibraryMenus](../src/menu/LibraryMenus.cpp) | `menu` |
| Physical button names and batteries | [Controller snapshots](../src/system/Controllers.cpp), [mapping decoder](../src/system/ControllerLabels.h) | `controllers` |
| Horizontal rows and visible posters | [Dashboard](../src/gui/Dashboard.h), [DashboardView](../src/gui/DashboardView.cpp), [PosterPage](../src/gui/DashboardViewCache.h) | `dashboard`, Cemu visual checks |
| Personal libraries and read-only play records | [Player menus](../src/menu/PlayerMenus.cpp), [PlayStats](../src/game/PlayStats.cpp) | `quick_settings`, `player_actions` |
| Platform filters, startup health and paired updates | [SearchTags](../src/game/SearchTags.h), [StartupHealth](../src/system/StartupHealth.h), [LauncherUpdate](../src/system/LauncherUpdate.h) | `player_tools`, `tests/test_prepare_update.py` |
| Favorites, recents, quick actions and touch targets | [QuickMenu](../src/menu/QuickMenu.cpp), [QuickSettings](../src/game/QuickSettings.cpp), [HintTargets](../src/gui/HintTargets.h), [PageDots](../src/gui/PageDots.h) | `quick_menu`, `quick_actions`, `quick_settings` |
| Theme selection, artwork and preference recovery | [Theme](../src/game/Theme.cpp), [ThemeMenu](../src/menu/ThemeMenu.h), [ListMenuFrame](../src/menu/ListMenuFrame.cpp) | `theme`, `menu`, `covers` |
| System app routing and user portraits | [System apps](../src/menu/SystemApps.h), [Accounts](../src/game/Accounts.cpp) | `system_apps`, `accounts` |
| Grid ownership, swaps and screen preferences | [Screen elements](../src/menu/ScreenElements.h), [Screen preference](../src/menu/ScreenPreference.h) | `menu`, `runtime`, `tests/cemu.py --grid-on-tv` |
| Platform handoff and return to the menu | [TitleLauncher](../src/game/TitleLauncher.cpp), [LaunchCheck](../src/game/LaunchCheck.h), [WiiDisplay](../src/game/WiiDisplay.cpp) | `launch`, `boundary` |
| Patch versions, cache and refresh | [Updates](../src/game/Updates.cpp), [UpdateList](../src/game/UpdateList.h), [UpdateBadges](../src/game/UpdateBadges.h) | `updates`, `updates_worker`, `threaded` |

Run a single check with `CXX=clang++ tests/run.sh picker`, substituting the desired name. The [test plan](usb-startup.md) covers dependencies, full suites and hardware checks.

## Quick actions and input

The grid owns selection, folders and layout. [HintBar](../src/gui/HintBar.cpp) borrows the themed bubble and badge textures and reuses captions until the active controller or folder label changes. [MainWindow](../src/menu/MainWindow.cpp) dispatches button edges and taps on the active screen. The row's last visible controller mapping, selection and screen prevent a controller switch from reinterpreting a tap. A page dot uses the last rendered order version. The page chooser binds the first title ID per page, then checks the live page before jumping. All starts use the existing launch checks.

Only the UI thread mutates quick settings. The reader limits each file to 2 KiB before allocation. A save compares the current bytes against the loaded file, writes and rereads the staging file, then swaps it into place with a previous-file fallback. On startup, a missing primary permits recovery from the previous file. Invalid versions block writes. Saving recent launches happens at the handoff boundary. It is best effort and never a requirement for launching. The history switch controls the selected library's recent list. The current persistent account ID selects an opt-in store. A slot number is suitable only for the current activity query. Missing personal settings fall back to shared mode, while a damaged profile disables writes. Recovery uses temporary defaults.

## Search and display decisions

- **Interaction.** Filtering and sorting are separate commands, following [Nintendo's All Software controls](https://en-americas-support.nintendo.com/app/answers/detail/a_id/68326). The search field keeps the words visible, offers a clear action and supports editing the last query. See [Apple's guidance for search fields](https://developer.apple.com/design/human-interface-guidelines/search-fields?language=objc_1). The original strip, sliders, search icon and empty state use the active theme.
- **Ranking.** Normalize names when their metadata changes. Bucket title IDs by match quality in one pass. An exact title or product code beats a name fragment. Preserve library order for ties and re-evaluate late name or product changes. Follow the first result during discovery until the player's first input, then follow their selection by ID. Filtering and alternative sorts keep the stored grid order intact.
- **Keyboard and privacy.** Search prefill is limited to 256 UTF-16 units and never splits a surrogate pair. Folder prompts start blank. Ordinary searches stay in memory. An explicit pin writes one line with up to 64 UTF-8 bytes to the current library's `quick-v3` record. Clearing the pin writes the older compatible format. A new personal profile starts without a pin. Recovery suppresses pins.
- **TV readability.** Check both bundled fonts from a normal seating distance, especially thin strokes, numbers and button labels. See [Android TV typography](https://developer.android.com/design/ui/tv/guides/styles/typography). Only the selected face is initialized. Automatic checks an optional custom font with a bounded read. The original font remains the fallback. A typeface change uses the same verified preference replacement and restart flow as a theme change.
- **Cover cost.** Cache each poster's title ID, lookup key and weak source reference. Recompute keys on visible ID or catalog key changes. Spend at most one upload attempt per frame on a poster page. [CoverUpload](../src/gui/CoverUpload.h) remembers failed allocations as well as successes. A new buffer or fresh selection allows another attempt. The gallery only needs four neighboring slots. The center uses the selected preview. In the `dashboard` test, 600 unchanged frames with 15 posters perform zero additional catalog key lookups, cover probes or uploads. The old per-frame loop would request 9,000 keys. Measure actual frame times separately on hardware.

### Offline search boundaries

The grid and its keyboard keep working independently. Opening the browser for the first time reads a bounded [versioned index](library-builder.md). Parsing checks length, CRC, field count, unique identities, UTF-8 and installer paths before replacing the snapshot. The parser keeps string views into the owned bytes. Rebinding drops previous live views before replacing the installed names. No row index or string view survives a rebind in the UI.

The render thread snapshots ready titles, resolves the active profile and owns dialog changes. A single worker sleeps between jobs. An occupied slot stays busy until the render thread consumes completion. Back discards the callback, so an old result cannot reopen over another screen. A confirmed wishlist write finishes for the profile that requested it. Shutdown drains accepted work before destroying the catalog. Only aggregate counts and timings enter the search log.

Scope selection narrows the input to installed or installer row numbers when possible. A letter mask rejects impossible matches before scanning aliases. Rank buckets keep direct matches ahead of partial and publisher matches. A second pass for a single typo only runs when direct matching returns nothing. One page creates up to three result buttons. Range selection bounds the number of controls in a publisher list, and requesting a cover sends only the chosen edition to the existing artwork worker.

The index never supplies a launch ID. Exact live IDs take priority. A product-only candidate requires a unique code, a matching normalized name and no conflicting known catalog ID. Ambiguous live games keep a separate searchable row. **Start** resolves the live entry again and uses the normal preflight. A package check reads only the selected metadata ID and cannot establish authorization or file integrity.

## Rules that keep the menu responsive

1. **Publish on the render thread.** The loader owns its scan, pending jobs and caches. It inserts each title into the list once. A snapshot copies pointers under a scoped lock. The list owns the objects until the loader has joined and the views have been torn down. Never retain an iterator into a growing vector. A worker must queue updates instead of mutating a visible object or making a GPU texture.
2. **Separate arrival from readiness.** A new batch can appear before all of its names or textures do. Only the ordered completion event advances the ready count. A corrected name for an already published title advances a separate revision. This allows the catalog to pick up corrections during a slow scan without repeatedly submitting the old list for every new name.
3. **Keep identities distinct.** The grid and folders use 64-bit title IDs. GameTDB lookup keys can change if a late entry shares a base product code. In that case every affected game gets a title-specific key. The matched GameTDB ID selects the cover file. Keep the existing `gamedb8.txt` columns and `LCV1` format compatible with preloaded caches.
4. **Keep rendering independent of I/O.** A change to selection, order or catalog keys can invalidate the cover window. The selected title takes priority over adjacent pages. The queue and its 48-image cache share the GameDb mutex. A hash index points at stable list nodes. Only a selection or page promotion changes recency. A thumbnail probe never replaces the requested title. The worker backs off after two failures reaching the artwork host and checks disk even during a cooldown. File reads, decoding and network operations run outside that lock. Shared image ownership keeps a displayed cover valid after eviction.
5. **Bind each label to its action.** Capture the target ID or option by value. Consume the selected action, detach the old dialog and then invoke it. This allows nested prompts, prevents duplicate activation and keeps optional rows independent of hard-coded indices. Avoid capturing stack references in stored callbacks.
6. **Prepare a full launch only after preflight.** The platform adapter returns a distinct outcome for a handoff request, an applet or an unavailable title. Only a full handoff runs the menu shutdown callback. A request still needs console validation. Keep original-menu restoration in the paired helper.

## Audio lifetime

Call `MenuAudio::start()` before creating the first `GuiSound`, including a channel enabled from the Quick menu. The pinned libgui worker registers its AX callback before the singleton constructor returns. The linker wraps `AXRegisterAppFrameCallback` in this RPX, substituting a guarded function only for libgui's mixer. Other callbacks pass through unchanged. If registration fails, the library stays usable with silent menus.

The guard admits one frame at a time after the singleton is published. The render thread logs the first completed callback. On exit, the menu closes admission, deregisters the callback and waits for a running mixer before freeing its music decoder. If a mixer is still active after 100 one-millisecond waits, the process keeps the sounds and handler alive until exit. An outstanding mixer prevents an immediate restart.

The [pinned sound worker](https://github.com/wiiu-env/libgui/blob/7895e052647f80bac355e1e45598df9a148615ea/source/sounds/SoundHandler.cpp#L256-L266) calls `AXQuit` before its [voice destructors](https://github.com/wiiu-env/libgui/blob/7895e052647f80bac355e1e45598df9a148615ea/include/gui/sounds/Voice.h#L64-L68) free the voices. The RPX wrapper defers that request only for this worker during `DestroyInstance`. The main thread calls the real `AXQuit` after the worker joins. Unrelated calls pass through. Recheck this ordering, join semantics and whether the wrapper is still needed when updating libgui. Repeat the host race tests, an audio-enabled Cemu lifecycle run and a console sound check.

## Runtime and diagnostics

The GX2 thread owns widget changes. Advance the shared grid once before deriving the current page, details and next cover requests. Invalidate the details on selection, title data, folder or catalog-key changes. A database generation change separately refreshes a displayed description or cover. The title index is protected by the list mutex. The loader and pending events share immutable icon bytes and swap event batches. Texture creation stays capped at three per frame.

The grid and the details view share a 64-byte-aligned, 17,600-byte vertex and UV mesh. The arrays have process lifetime and are read-only after the initial GPU cache invalidation. Never assign them to an owning GUI buffer. The deferred deletion queue retires removed widgets after two frame boundaries. A destructor can queue another widget. Only the renderer drains the queue. The main thread may discard remaining pointers once the renderer joins.

A system app can return with a new video object and a different display mode. Release the cached text layer after GX2 has finished its work. Pass the current video pointer into the next frame and recreate the texture and context on demand.

The render loop records the duration of each foreground frame in microseconds before the VSync wait. The 300-entry ring never allocates. Opening Diagnostics copies the ring onto the stack, sorts only the used entries and reports nearest-rank P95 and P99 alongside mean, peak and counts above 16,667 and 20,000 microseconds. Recording stays O(1). See [library scaling](performance.md) for costs and comparison instructions. Detailed slow-frame logs are limited to one per 300 frames. VSync and deferred resource retirement are outside the timed interval. USB query times use the loader clock and end before icon reads.

Both catalogs stream decompressed XML in 128 KiB blocks. Incomplete game records are bounded to 1 MiB. Matches remain provisional until decompression and archive validation finish. Check cancellation between records. A worker that successfully initializes network services must finalize them after failed setup or at shutdown. The cover counters are independent 32-bit atomic values sampled on demand. They count operations and can change between reads. Avoid per-frame logging, network telemetry or metrics writes to SD.

## Screen swaps and startup cost

[PlazaView](../src/gui/PlazaView.cpp) belongs to the window. The grid and TV frame borrow the view. The active portrait outlives both. The optional gallery borrows the selected cover only while drawing and retires its side thumbnails through the same deferred queue as the dashboard. The scene reads the current display order only when the selected ID matches its slot. Decorative tiles have no hit targets. [Plaza](../src/gui/Plaza.h) handles paths and temporary views independently of GX2. The host tests are `plaza` and `gallery`.

[ResidentCast](../src/gui/ResidentCast.h) selects indices for the 30 plaza and six background figures. Existing visitors stay cached as the fallback. Heroes and custom art use at most eight more 64 × 96 sprites per bank. Both displays reuse those textures. A cast change adds at most one upload per frame, and a failed bank remains disabled until restart. [ResidentLoader](../src/gui/ResidentLoader.h) owns a single asynchronous read. The loader returns CPU bytes only, with the validated count retained after the last upload. GPU textures retire through the normal two-frame deletion queue.

[PlazaWorld](../src/gui/PlazaWorld.h) resolves an explicit scene first, then the selected custom pack's scene, then the courtyard. The companion keeps one backdrop and up to one small moving detail. A successful replacement retires the old texture through the normal resource path. An unavailable replacement leaves the last usable scene in place. The shared tick drives both the crowd and the moving detail. A pending or still custom pack holds the tick. A background-only grid uses the cast without loading a landscape.

The custom file starts with `LPR1`, `LPR2` or `LPR3`, a big-endian 32-bit count (1–8) and a big-endian CRC32 of the decoded payload following this 12-byte header. LPR1 contains only image records. LPR2 and LPR3 prefix them with four bytes. The scene is 0 for Classic, 1 for Market Day, 2 for Sky Islands or 3 for Lantern Lane. Next is a still flag of 0 or 1, then two zero bytes. Reject any other values. The loader retains the scene and flag after releasing the source pixels. Each record contains a fixed 18-byte top-left uncompressed TGA header followed by 64 × 96 BGRA pixels at four bytes per pixel. Only this exact format is accepted. The checksum detects accidental damage.

LPR3 stores one zlib stream of the concatenated sprite records starting at byte 16. The reader checks the count, reserved bits and length before allocating. The stream must shrink the records, consume every input byte and produce exactly `count × 24,594` bytes. The file worker normalizes LPR3 to LPR2 and applies the same checks before returning to the UI. On failure the existing visitor fallback remains available. Studio caches one compressed roster, so changing a scene or pausing only requires updating the prefix and checksum on export.

[Package Plaza](../tools/themes/package-plaza.mjs) checks the six console scene PNGs against a combined 160 KiB budget, the offline editor against 1 MiB and each built-in preset against 96 KiB. It exports only the approved files and a SHA-256 manifest. The [shipping check](../tests/ship_plaza.sh) feeds the generated presets through the C++ reader before publishing the optional archive. The matched updater ZIP remains separate.

Run `node tests/test_residents.mjs` for the Mac packer. Use `CXX=clang++ tests/run.sh residents` for the renderer inputs, switching, failures and worker lifetime. An optional absolute pack filename after `residents` verifies an actual tool output.

A single grid owns the page, motion, search results, icon buttons and poster textures. Swapping exchanges the grid and details pointers in the two display lists. The badge and user controls stay on the correct screen. Input routing samples the original orientation to avoid applying a GamePad tap twice. Both widgets stay attached, including during a TV-first startup. The TV corner badge rejoins the display list for destruction when detached. Screen changes settle for 45 frames before writing. Returning to the saved position cancels the pending write.

For a warm library, [IconBytes](../src/game/IconBytes.h) shares the aligned LIC1 allocation across validated TGA ranges. A pending render event holds the file alive even if a refreshed icon replaces that range in the cache. Fresh icons own their sanitized vectors. A 315-entry synthetic cache with 128 × 128 RGBA icons avoids copying 20,649,510 bytes of image data into a second set of vectors. The initial file read, texture uploads and occasional cache rewrites still cost time. Measure total RAM and wall-clock time independently on hardware.

Account headers request just the current portrait. Text-only lists request none. The picker can request every portrait. Boot markers and small preference reads have size limits. Only the current account's chosen privacy settings control recent launches.

## Launch and storage behavior

The launcher signals the loader and artwork worker before joining the version check. It still joins all workers before a permanent handoff. Returning applets and failed preflight checks keep the workers available. Logging separates the first menu frame, the first observed successful scan, the first completed details batch, launch classification, worker shutdown and total launch preparation. The preparation measurement includes worker shutdown. It excludes the operating system handoff, game loading and player time in a Wii display prompt.


Use a new launch plan for each attempt. A fresh MCP record supplies the target ID, type and exact metadata path. A Wii app type is conclusive. For other games, read the two Wii flags from the title directory or use a matching ACP metadata record. A display prompt retains that choice by value. After the prompt, revalidate ID, path and type before changing the screen setting. Never infer Wii mode from cover art or a name. Applets keep the worker threads running. System handoff does not establish playability.

The startup worker publishes USB counts under the list lock. Device enumeration and the title list can succeed independently. A short list can reduce the latest count without removing earlier icons. Read the current snapshot again when a user inspects an update. An update record arriving during a dialog may have resolved the badge already.

Keep manual folder decisions separate from generated storage groups. Apply saved order to browse results only. Store IDs, including slots temporarily absent from the library. Verify the destination against the displayed order before writing. The new layout file is independent of the older folder file.

The pinned build exposes profile selection and system overlays. The menu uses them for navigation. Neither a version list nor a Download Management shortcut provides a verified transaction for installing software. This branch leaves game installation and system account changes to the system UI.

## Theme artwork and switching

Select a theme once per launch, before constructing any textures. The picker reads only its four thumbnails and the preview the user opens. It never changes the resource mapping while cached tiles or text layers are live. A successful preference write requests a fresh menu. A failed write leaves the current screens and workers running. A missing illustrated control falls back to its dark variant and then the base image.

Regenerate the eight search controls from the repository root with `node tools/themes/search.mjs` and `rsvg-convert` installed. Keep the strip dimensions and [touch areas](../src/gui/SearchUi.h) aligned. The search strip is decoded on first use and the empty panel only after a search with no hits. See [font provenance and licensing](../licenses/Atkinson-Hyperlegible.md).

The [art generator](../tools/themes/build.mjs) emits PNGs into the flat `data/images` directory. The normal build embeds these files and needs no generator. For artwork changes, run `node tools/themes/build.mjs` with Node.js 22 and librsvg's `rsvg-convert` available. The gallery under `docs/themes` uses the same scenes and illustrative sample games as the in-menu previews. Host font selection can change lettering in these samples. The running title labels use the launcher's font.

Keep texture names unique, with C-compatible stems. The build compares the complete resource table with the ignored `src/resources/filelist.h`. It catches case-insensitive filename collisions and updates the header even for a single rename. Use `tests/run.sh covers` with libgd to decode every embedded theme PNG, check background opacity and verify that selection overlays leave the icon centers transparent. Run `tests/run.sh menu` and `tests/run.sh theme` for navigation and interrupted preference saves.

## Stress and regression checks

| Failure or cost | Guard | How to exercise it |
| --- | --- | --- |
| Returning to the foreground with recycled video memory | Initialize the frame counter and color and depth buffers at construction. Log display enablement. | [Cemu stress build](cemu.md#stress-the-live-menu) begins with nonzero storage. All profiles require first-frame evidence. |
| Empty view after leaving a late page | [GridViewport](../src/gui/GridViewport.h) snaps on layout changes and culls offscreen columns while scrolling. | `tests/run.sh picker` checks 274 pages, 500 layout changes, pointer edges and interrupted movement. |
| Lost widget owners and duplicated dialog work | [ScreenElements](../src/menu/ScreenElements.h) owns the controls and their texture references. Six panel textures are acquired on demand and shared through the current theme session. | `tests/run.sh menu` repeats ownership teardown and texture reuse. The Cemu driver times dialog opens and checks settled references. |
| Huge custom icons, invalid names and interrupted cache output | Fit custom images inside 128 × 128. Bound records, preserve complete records on truncated input and stream output through an aligned 256 KiB buffer. | `tests/run.sh startup` covers malformed and oversized inputs, partial writes, unchanged warm launches and byte comparisons for 999 icons. |
| Rapid focus changes during discovery | Select the nearest nonempty page by its distance to focus. Rebuild only on layout updates. | `tests/run.sh startup` compares the entire sequence against a reference after arrivals, layout changes and ties. |
| Alphabetical sorting of duplicate names | Preserve rank, system priority and ID inside each name group. | `tests/run.sh picker` includes a 4,096-way tie. The Cemu probe switches between Fixture 990 and Fixture 099. |
| An old page after reordering or an empty search | Resolve page from the current compact slot. Invalidate the page on layout and catalog changes. | `tests/run.sh library` covers first and last pages, reversed IDs, invalid slots and unreadable names. |
| Bad XML followed by a valid game | Search for nested openings inside each record. Keep the last valid opening and honor cancellation. | `tests/run.sh gamedb` varies the chunk width from one byte through the whole test archive payload. |
| Selected art delayed by stale prefetch | Cancel the superseded artwork transfer without marking the interrupted item missing. | `tests/run.sh catalog` pauses a transfer, changes selection, checks local artwork and retries. Also run `tests/run.sh threaded`. |
| Cache expansion and invalid image sizes | Check both node and byte limits. Reject implausible [image dimensions](../src/game/CoverHeader.h) before decoding. | `tests/run.sh catalog` and `tests/run.sh covers` check tiny records, row and file overflow, JPEG and PNG data, and ownership after 3,840 cover replacements. |
| Title discovery mistaken for rendered UI | Verify startup markers, matching textures and view changes separately. | `python3 -B tests/test_cemu.py` includes incomplete workloads, a stress binary in a normal profile and inconsistent counters. |

The icon writer keeps the LIC1 format and its existing 64 MiB file limit. The limit applies to a reusable cache, independent of the number of installed games. An interrupted write can leave a partial cache. The next load retains valid complete records and fills gaps from the scanned titles. Oversized metadata is ignored before creating unbounded collections. The loader accepts up to 8,192 records per cache. GameTDB shares that count between positive and negative matches and separately caps missing artwork.

The 999-title fixture contains 65,488,446 bytes of TGA data and 65,500,438 bytes of serialized icon cache. The writer uses at most 262,144 bytes of output working space instead of another full cache. This excludes the input icons, textures, file-system buffers and driver allocations. Process footprint includes the emulator, graphics stack and caches. Use Linux LeakSanitizer on the host tests to check reachable object lifetime alongside the menu counters. Only on-console testing can measure console memory traffic and physical device latency.

Run `CXX=clang++ tests/run.sh cache_benchmark` for a host-only timing sample. It builds with optimization, discards two warm-ups and measures 100 copies and parses of an in-memory 999-icon file. The median and nearest-rank p95 exclude cache construction, result validation and destruction. The reported GiB/s divides serialized input size by median elapsed time. Do not use it to infer memory bus speed, SD throughput, console FPS or boot time. Measurements are informational. The regular sanitizer suites check correctness separately.

## Refactoring practice

Write a test for the current behavior first. Make a focused change, run the relevant check and keep behavior changes identifiable in review. [Refactoring.Guru on incremental changes](https://refactoring.guru/refactoring/how-to)

Extract a class when it can own a coherent set of data and operations, as the cover queue does. A small helper function is enough for shared calculations. [Extract Class](https://refactoring.guru/extract-class) and [Extract Method](https://refactoring.guru/extract-method)

Menu callbacks are a lightweight use of the Command pattern. Keep the list widget independent of folder storage, display decisions and launch services. [Command](https://refactoring.guru/design-patterns/command)

Use synthetic fixtures in version control. Keep personal console exports, keys, title lists, artwork and generated cache files outside the repository.


## Player dashboard boundaries

- **Layouts** share the picker, selection ID and launch path. Rows reorders the root list for navigation and tracks each collection's cursor. Rows returns to the usual grid inside folders and search results. Covers uses the catalog worker and at most 15 visible posters. The UI uploads at most one 128 × 164 thumbnail per refresh and falls back to the title icon.
- **Input** samples the GamePad battery inside the existing VPAD read. Wireless snapshots use WPAD and optional read-only Bloopair queries. Probe a Pro channel on first use or explicit refresh. Clear its snapshot on disconnect. The [Bloopair adapter](../src/system/Controllers.cpp) limits the firmware-specific lookup to the recognized interface version. Keep hardware checks in the [controller acceptance plan](player-dashboard.md#controller-center).
- **Activity** resolves optional nn_pdm functions on demand, validates the active slot and bounds the record count. An incomplete reply cannot establish a ranking. Never increment system play counts from the recent-launch list.
- **Startup and updates** are independent. The health monitor owns only two exact marker files. The updater has a fixed pair of destinations and an injected move operation for fault tests. It never interprets paths from the manifest. Computer staging checks the downloaded archive against the release asset digest. See [recovery and update testing](player-dashboard.md#startup-recovery).

## Release verification

Use a numeric tag such as `v1.2.3`. The release workflow validates the tag against the same expression as the download tool and passes it into a clean menu build. Without the tag, the version shown in logs and the updater is `development`.

The build job passes both compiled artifacts through the production updater. The release job repeats this with the actual ZIP before publishing. Run `CXX=clang++ tests/run.sh player_tools "$PWD/launchiine-v1.2.3.zip"` locally with the corresponding archive name. The runner uses a temporary directory and substitutes the network response. It checks staging, default cancellation, incomplete rollback pairs, detection of a damaged final byte, installation and byte-for-byte preservation of the prior files. Console filesystem behavior and recovery after real power loss still require separate validation.
