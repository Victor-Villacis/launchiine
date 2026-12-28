# Changing the library and menu

The loader discovers installed titles. The render thread owns visible state. A separate GameTDB worker resolves names and artwork. None of the three can make an installed title launchable simply by listing it.

## Where to make a change

| Concern | Production code | Host check |
| --- | --- | --- |
| Late USB scans, title lifetime, events | [GameList](../src/game/GameList.cpp), [StartupScan](../src/game/StartupScan.h) | `startup`, `threaded` |
| Which title gets its name and icon next | [TitleLoadOrder](../src/game/TitleLoadOrder.h) | `startup` |
| Folder membership, sort order and search | [PickerIndex](../src/gui/PickerIndex.h), [GamePicker](../src/gui/GamePicker.h) | `picker` |
| Installed title IDs, catalog keys and adjacent pages | [TitleId](../src/game/TitleId.h), [TitleCatalog](../src/menu/TitleCatalog.cpp) | `library` |
| GameTDB matches, disk cache and worker | [GameDbMatch](../src/game/GameDbMatch.h), [GameDb](../src/game/GameDb.cpp) | `gamedb`, `catalog`, `threaded` |
| Cover priority, eviction, decoding | [CoverQueue](../src/game/CoverQueue.h), [GameDb](../src/game/GameDb.cpp) | `catalog`, `covers` |
| Dialog actions, GamePad and TV updates | [MenuActions](../src/menu/MenuActions.h), [ScreenElements](../src/menu/ScreenElements.h), [MainWindow](../src/menu/MainWindow.cpp) | `menu` |
| Platform handoff and return to the menu | [TitleLauncher](../src/game/TitleLauncher.cpp), [LaunchCheck](../src/game/LaunchCheck.h) | `launch` |

Run a single check with `CXX=clang++ tests/run.sh picker`, substituting the desired name. The [test plan](usb-startup.md) covers dependencies, full suites and hardware checks.

## Rules that keep the menu responsive

1. **Publish on the render thread.** The loader owns its scan, pending jobs and caches. It inserts each title into the list once. A snapshot copies pointers under a scoped lock. The list owns the objects until the loader has joined and the views have been torn down. Never retain an iterator into a growing vector. A worker must queue updates instead of mutating a visible object or making a GPU texture.
2. **Separate arrival from readiness.** A new batch can appear before all of its names or textures do. Only the ordered completion event advances the ready count. A corrected name for an already published title advances a separate revision. This allows the catalog to pick up corrections during a slow scan without repeatedly submitting the old list for every new name.
3. **Keep identities distinct.** The grid and folders use 64-bit title IDs. GameTDB lookup keys can change if a late entry shares a base product code. In that case every affected game gets a title-specific key. The matched GameTDB ID selects the cover file. Keep the existing `gamedb8.txt` columns and `LCV1` format compatible with preloaded caches.
4. **Keep rendering independent of I/O.** A change to selection, order or catalog keys can invalidate the cover window. The selected title takes priority over adjacent pages. The queue and its 48-image cache share the GameDb mutex. File reads, decoding and network operations run outside that lock. Shared image ownership keeps a displayed cover valid after eviction.
5. **Bind each label to its action.** Capture the target ID or option by value. Consume the selected action, detach the old dialog and then invoke it. This allows nested prompts, prevents duplicate activation and keeps optional rows independent of hard-coded indices. Avoid capturing stack references in stored callbacks.
6. **Prepare a full launch only after preflight.** The platform adapter returns a distinct outcome for a handoff request, an applet or an unavailable title. Only a full handoff runs the menu shutdown callback. A request still needs console validation. Keep original-menu restoration in the paired helper.

## Refactoring practice

Write a test for the current behavior first. Make a focused change, run the relevant check and keep behavior changes identifiable in review. [Refactoring.Guru on incremental changes](https://refactoring.guru/refactoring/how-to)

Extract a class when it can own a coherent set of data and operations, as the cover queue does. A small helper function is enough for shared calculations. [Extract Class](https://refactoring.guru/extract-class) and [Extract Method](https://refactoring.guru/extract-method)

Menu callbacks are a lightweight use of the Command pattern. Keep the list widget independent of folder storage, display decisions and launch services. [Command](https://refactoring.guru/design-patterns/command)

Use synthetic fixtures in version control. Keep personal console exports, keys, title lists, artwork and generated cache files outside the repository.
