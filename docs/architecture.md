# Changing the library and menu

The loader discovers installed titles. The render thread owns visible state. A separate GameTDB worker resolves names and artwork. None of the three can make an installed title launchable simply by listing it.

## Where to make a change

| Concern | Production code | Host check |
| --- | --- | --- |
| Late USB scans, title lifetime, events | [GameList](../src/game/GameList.cpp), [StartupScan](../src/game/StartupScan.h), [UsbStatus](../src/game/UsbStatus.h) | `startup`, `threaded` |
| Which title gets its name and icon next | [TitleLoadOrder](../src/game/TitleLoadOrder.h) | `startup` |
| Folder membership, sort order and search | [PickerIndex](../src/gui/PickerIndex.h), [GamePicker](../src/gui/GamePicker.h), [GridOrder](../src/game/GridOrder.cpp) | `picker`, `order` |
| Installed title IDs, catalog keys and adjacent pages | [TitleId](../src/game/TitleId.h), [TitleCatalog](../src/menu/TitleCatalog.cpp) | `library` |
| GameTDB matches, disk cache and worker | [GameDbMatch](../src/game/GameDbMatch.h), [GameDb](../src/game/GameDb.cpp) | `gamedb`, `catalog`, `threaded` |
| Cover priority, eviction, decoding | [CoverQueue](../src/game/CoverQueue.h), [GameDb](../src/game/GameDb.cpp) | `catalog`, `covers` |
| Dialog actions, GamePad and TV updates | [MenuActions](../src/menu/MenuActions.h), [ScreenElements](../src/menu/ScreenElements.h), [MainWindow](../src/menu/MainWindow.cpp), [LibraryMenus](../src/menu/LibraryMenus.cpp) | `menu` |
| Theme selection, artwork and preference recovery | [Theme](../src/game/Theme.cpp), [ThemeMenu](../src/menu/ThemeMenu.h), [ListMenuFrame](../src/menu/ListMenuFrame.cpp) | `theme`, `menu`, `covers` |
| Platform handoff and return to the menu | [TitleLauncher](../src/game/TitleLauncher.cpp), [LaunchCheck](../src/game/LaunchCheck.h), [WiiDisplay](../src/game/WiiDisplay.cpp) | `launch`, `boundary` |
| Patch versions, cache and refresh | [Updates](../src/game/Updates.cpp), [UpdateList](../src/game/UpdateList.h), [UpdateBadges](../src/game/UpdateBadges.h) | `updates`, `updates_worker`, `threaded` |

Run a single check with `CXX=clang++ tests/run.sh picker`, substituting the desired name. The [test plan](usb-startup.md) covers dependencies, full suites and hardware checks.

## Rules that keep the menu responsive

1. **Publish on the render thread.** The loader owns its scan, pending jobs and caches. It inserts each title into the list once. A snapshot copies pointers under a scoped lock. The list owns the objects until the loader has joined and the views have been torn down. Never retain an iterator into a growing vector. A worker must queue updates instead of mutating a visible object or making a GPU texture.
2. **Separate arrival from readiness.** A new batch can appear before all of its names or textures do. Only the ordered completion event advances the ready count. A corrected name for an already published title advances a separate revision. This allows the catalog to pick up corrections during a slow scan without repeatedly submitting the old list for every new name.
3. **Keep identities distinct.** The grid and folders use 64-bit title IDs. GameTDB lookup keys can change if a late entry shares a base product code. In that case every affected game gets a title-specific key. The matched GameTDB ID selects the cover file. Keep the existing `gamedb8.txt` columns and `LCV1` format compatible with preloaded caches.
4. **Keep rendering independent of I/O.** A change to selection, order or catalog keys can invalidate the cover window. The selected title takes priority over adjacent pages. The queue and its 48-image cache share the GameDb mutex. File reads, decoding and network operations run outside that lock. Shared image ownership keeps a displayed cover valid after eviction.
5. **Bind each label to its action.** Capture the target ID or option by value. Consume the selected action, detach the old dialog and then invoke it. This allows nested prompts, prevents duplicate activation and keeps optional rows independent of hard-coded indices. Avoid capturing stack references in stored callbacks.
6. **Prepare a full launch only after preflight.** The platform adapter returns a distinct outcome for a handoff request, an applet or an unavailable title. Only a full handoff runs the menu shutdown callback. A request still needs console validation. Keep original-menu restoration in the paired helper.

## Launch and storage behavior

Use a new launch plan for each attempt. A fresh MCP record supplies the target ID, type and exact metadata path. A Wii app type is conclusive. For other games, read the two Wii flags from the title directory or use a matching ACP metadata record. A display prompt retains that choice by value. After the prompt, revalidate ID, path and type before changing the screen setting. Never infer Wii mode from cover art or a name. Applets keep the worker threads running. System handoff does not establish playability.

The startup worker publishes USB counts under the list lock. Device enumeration and the title list can succeed independently. A short list can reduce the latest count without removing earlier icons. Read the current snapshot again when a user inspects an update. An update record arriving during a dialog may have resolved the badge already.

Keep manual folder decisions separate from generated storage groups. Apply saved order to browse results only. Store IDs, including slots temporarily absent from the library. Verify the destination against the displayed order before writing. The new layout file is independent of the older folder file.

The pinned build exposes profile selection and system overlays. The menu uses them for navigation. Neither a version list nor a Download Management shortcut provides a verified transaction for installing software. This branch leaves installation and account changes to the system UI.

## Theme artwork and switching

Select a theme once per launch, before constructing any textures. The picker reads only its four thumbnails and the preview the user opens. It never changes the resource mapping while cached tiles or text layers are live. A successful preference write requests a fresh menu. A failed write leaves the current screens and workers running. A missing illustrated control falls back to its dark variant and then the base image.

The [art generator](../tools/themes/build.mjs) emits PNGs into the flat `data/images` directory. The normal build embeds these files and needs no generator. For artwork changes, run `node tools/themes/build.mjs` with Node.js 22 and librsvg's `rsvg-convert` available. The gallery under `docs/themes` uses the same scenes and illustrative sample games as the in-menu previews. Host font selection can change lettering in these samples. The running title labels use the launcher's font.

Keep texture names unique, with C-compatible stems. If renaming assets without changing the file count, force regeneration of the ignored `src/resources/filelist.h` before an incremental build. Use `tests/run.sh covers` with libgd to decode every embedded theme PNG, check background opacity and verify that selection overlays leave the icon centers transparent. Run `tests/run.sh menu` and `tests/run.sh theme` for navigation and interrupted preference saves.

## Refactoring practice

Write a test for the current behavior first. Make a focused change, run the relevant check and keep behavior changes identifiable in review. [Refactoring.Guru on incremental changes](https://refactoring.guru/refactoring/how-to)

Extract a class when it can own a coherent set of data and operations, as the cover queue does. A small helper function is enough for shared calculations. [Extract Class](https://refactoring.guru/extract-class) and [Extract Method](https://refactoring.guru/extract-method)

Menu callbacks are a lightweight use of the Command pattern. Keep the list widget independent of folder storage, display decisions and launch services. [Command](https://refactoring.guru/design-patterns/command)

Use synthetic fixtures in version control. Keep personal console exports, keys, title lists, artwork and generated cache files outside the repository.
