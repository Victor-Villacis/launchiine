# Living plaza and gallery

The GamePad can keep the Classic grid while the TV shows visitors walking under the games near your selection. Press **X** or **1** on a Wii Remote to trade screens. The companion follows your selection, including in a folder or a search. Only the grid launches a game.

| GamePad · Classic | TV · Living plaza |
| --- | --- |
| ![Classic grid showing tile 300](screenshots/plaza-grid.png) | ![Plaza with the same selection and four neighboring games](screenshots/plaza-light.png) |

These Cemu captures show numbered fixtures. The profile has no Mii image.

## Try a view

On the grid, flick the **right stick** left or right to preview game details, plaza and gallery. This does not save anything. Flick **up** to choose a view to keep. With a Wii Remote use **B** on the main grid, then **Library and layout → Change view**. The GamePad shortcut is **ZL → Library and layout → Change view**.

| Saved choice | Grid | Other screen |
| --- | --- | --- |
| Game details | Original layout | Artwork and description |
| Living plaza on second screen | Original layout | Local visitors and up to five game icons |
| Cover gallery on second screen | Original layout | A large cover and up to four neighbors |
| Plaza behind grid + details | Visitors behind the tiles | Artwork and description |
| Plaza on both screens | Visitors behind the tiles | Full plaza |

**Game details** is the default and the lowest-cost option. **Living plaza on second screen** keeps the grid visually quiet. Turning off **Quick menu → Menu preferences → Grid animation** holds the crowd still. For the lowest rendering cost, switch back to **Game details**. Still scenes continue to draw.

Choices follow the shared or personal library. Saving a decorated view writes quick-v5. Versions 1–4 are still read. Before returning to a build that only understands quick-v4, save **Game details** in each library that used a new view. Recovery skips the optional views without overwriting your settings.

![Gallery with a centered group at the end of a 300-title library](screenshots/plaza-gallery.png)

## Where the people come from

Launchiine borrows the current profile's portrait texture from the user button when available. The portrait rides on an animated figure in the foreground. The other visitors are original illustrations. No extra accounts are queried, no portraits are exported and no community posts are fetched. Picture bubbles are local reactions. The plaza includes no spoken chat or autoplay video.

For Nintendo's 3D Miis and original plaza, open **ZL → System apps → WaraWara Plaza** and follow the handoff to Nintendo's menu. Its own grid and title limit apply there. Launchiine has its own grid and draws its own second screen.

[Cemu 2.6's account service](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/nn_act/nn_act.cpp#L376-L381) leaves the portrait function unimplemented. A zero-byte account image is expected there. This is separate from the resources that games using a Mii renderer may require. No system files are required to use this view.

## Performance and recovery

- The renderer prepares at most one embedded asset per frame after the grid becomes interactive. After the first visit it can reuse the textures. A missing background disables the affected view and leaves the normal controls available.
- The plaza places 30 small visitors under five floating tiles. The optional grid layer adds six. The number of visitors does not grow with library size. Missing icons are skipped until the grid has uploaded them.
- The gallery reuses the full-size details cover. Its four side slots use existing cached artwork, with at most one new thumbnail upload per refresh. It falls back to the game icon. Neighbor slots stop at the edge of the list. A missing side image can stay blank until the cache is filled.
- Scene assets and a previously prepared details buffer can remain in memory until restart. Switch views only after the initial warm-up when comparing smoothness. Hiding the plaza stops its drawing work.
- To regenerate the embedded art, run `node tools/themes/courtyard.mjs`, `node tools/themes/visitors.mjs` and `node tools/themes/plaza.mjs` with Node, rsvg-convert and ImageMagick 7 available.

## Before daily use

On your console, compare Game details and Living plaza with the same user, USB drive, theme and audio settings. Check the [diagnostics](performance.md) after the library settles. Navigate a full page, a short last page, a folder and a search. Swap the screens twice, open and cancel a dialog, then close a known working game normally. Check that the same game is selected. Verify the active user's portrait after changing accounts. If motion feels uneven or controls lag, choose Game details and compare again.

## Emulator samples

These short runs used Cemu 2.6 on macOS with Vulkan, two separate unobscured windows, 300 numbered titles, Classic, Midnight, fast startup, grid motion and both audio paths. Cold and warm refer to the Launchiine icon cache. The baseline and both-screen plaza used the same lifecycle executable. These samples preceded a final nameplate position adjustment. The uninstrumented package was tested separately. The portrait check used a disposable build with a synthetic account icon and selected four distinct tiles using injected pointer coordinates on channels 1–4. This extra test checks the on-screen routing. It cannot test the sensor bar or radio. No personal data or console system files were used.

| View | Cache | Interactive ms | Idle FPS | Navigation FPS | Dialog FPS | Idle work P95 ms | Navigation work P95 ms | Dialog work P95 ms | Worst interval ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Game details | cold | 574 | 60.1 | 60.1 | 57.3 | 0.58 | 4.35 | 2.94 | 85.8 |
| Plaza on both screens | cold | 609 | 60.1 | 57.2 | 57.3 | 1.23 | 4.96 | 4.58 | 86.2 |
| Plaza with synthetic portrait | cold | 653 | 59.1 | 60.1 | 56.6 | 2.05 | 4.87 | 4.22 | 99.8 |
| Game details | warm | 594 | 60.1 | 60.1 | 57.3 | 0.59 | 4.25 | 3.00 | 83.8 |
| Plaza on both screens | warm | 655 | 60.1 | 60.1 | 56.6 | 0.79 | 4.20 | 3.05 | 102.9 |

The driver measured 60 idle, 60 navigation and 80 dialog intervals. Work ends before the wait for display sync. The worst interval includes that wait. Short samples are sensitive to shader compilation, focus and host load. Earlier runs with overlapping emulator windows showed intermittent stalls even with decoration off. These observations do not isolate a cause or predict console frame rates. See [the lifecycle procedure](cemu.md) to reproduce the comparison.
