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

![Gallery with a centered group at the end of a 300-title library](screenshots/plaza-gallery.png)

## Choose who walks around the plaza

Open **ZL → Library and layout → Change view → Plaza setup**. Flicking the right stick up opens **Change view** directly. The menu marks the saved cast. If you started in Game details or Gallery, pick **Living plaza on second screen**, **Plaza behind grid + details** or **Plaza on both screens** after picking a cast. Your Classic, Rows or Covers layout stays in place.

| Residents | What appears |
| --- | --- |
| Visitors | The original walkers. Existing profiles keep this default. |
| Arcade heroes | Eight original characters including the canyon lynx, lantern moth and twilight knight. |
| Visitors + heroes | Alternating walkers from both sets. |
| My character pack | One to eight of your own illustrations, repeated across the crowd. |

| Arcade heroes · Light | Visitors + heroes · Midnight |
| --- | --- |
| ![Arcade heroes in a 300-title Cemu library](screenshots/plaza-heroes.png) | ![Heroes and visitors gathered below game icons](screenshots/plaza-mixed.png) |

| Canyon lynx | Lantern moth | Elderberry scribe | Kiln guardian |
| :---: | :---: | :---: | :---: |
| ![Canyon lynx](../data/images/plaza_hero0.png) | ![Lantern moth](../data/images/plaza_hero1.png) | ![Elderberry scribe](../data/images/plaza_hero2.png) | ![Kiln guardian](../data/images/plaza_hero3.png) |

| Tide-pool diver | Alpine owl | Comet courier | Twilight knight |
| :---: | :---: | :---: | :---: |
| ![Tide-pool diver](../data/images/plaza_hero4.png) | ![Alpine owl](../data/images/plaza_hero5.png) | ![Comet courier](../data/images/plaza_hero6.png) | ![Twilight knight](../data/images/plaza_hero7.png) |

The active user's portrait remains separate when available. The cast is shared or personal according to the current library. There is one optional artwork file for the whole console. The launcher has no character downloads or extraction step.

### Plaza Studio

Choose a **scene**, pick a **cast** and toggle **motion**. The offline Studio saves all three choices in one file. Your Classic grid stays in place.

![The Studio preview cycles through Market Day, Sky Islands and Lantern Lane](screenshots/plaza-worlds.gif)

1. Open `Plaza Studio.html` from the extracted **plaza-studio** Build artifact on your computer. Use the arrows above the characters to try Market Day, Sky Islands, Lantern Lane or Classic.
2. Search or filter the 48 residents. Choose one to eight in order or take a whole set. **Shuffle** mixes them. **Undo** also restores the previous scene or motion choice.
3. Leave motion on for a turning windmill, a drifting airship or a floating lantern. Turn it off to hold the entire plaza still. Choose **Save pack** for automatic lossless compression. **Open pack** lets you edit a previously saved Studio lineup. The [pack guide](../extras/plaza/README.md) includes model credits.
4. With the matching launcher installed and the console off, place one pack at `wiiu/launchiine/residents.lpr`. Restart. Flick the right stick up, choose **Plaza setup → My character pack** and use **Living plaza on second screen**. Leave **Scene** on **From pack**.

To try a scene without a computer, choose **Plaza setup → Scene** and pick any backdrop. This overrides the pack's backdrop for that library. It also works with Visitors, Arcade heroes and the mixed cast. **From pack** falls back to the original courtyard when there is no selected custom scene. The landscape appears on the companion screen. A grid background shows the walkers only. **Game details** turns the plaza off.

![Plaza Studio showing a custom lineup with two open slots](screenshots/plaza-studio.png)

The TV composition leaves space for the game icons. Here are the same six residents plus the chef and jester in a 300-title Cemu library.

![Market Day running in Cemu](screenshots/plaza-studio-cemu.png)

### Build a custom pack on a computer

Start with one to eight static PNGs you created or have permission to use, ideally full-body characters on a transparent background. Use Node 22.2 or later and ImageMagick 7 with the `magick` command available. From the repository root on your Mac, run the following with your own filenames.

```sh
node tools/themes/pack-residents.mjs --compact --output "$HOME/Desktop/residents.lpr" \
  "$HOME/Pictures/pilot.png" "$HOME/Pictures/explorer.png"
```

The command uses the shared codec in `extras/plaza/studio/pack.mjs`. Run it from a repository checkout. Omit `--compact` for an LPR1 file compatible with earlier builds.

Each PNG can use up to 16 MiB and 8,388,608 pixels, with a 4,096-pixel limit per side. The tool scales proportionally to fit 64 × 90, centers the artwork horizontally and leaves six transparent rows beneath the feet. Draw the subject close to the bottom of the source image to avoid floating characters. The input files stay unchanged. Use `--force` only to replace a previous output file.

Build in an existing local directory. The default safe output operation needs a filesystem that supports hard links. When you are ready to install your own art, copy just `residents.lpr` to `wiiu/launchiine/residents.lpr` with the console off. Restart the menu after changing the pack, then choose **My character pack**. If the pack is missing or damaged, a notice appears and the regular visitors remain available. Choose **Visitors** to stop using it.

### Compatibility

This build accepts LPR1, LPR2 and compressed LPR3. No conversion is required. **Save pack** and the packaged presets normally use LPR3. For the first Worlds launcher, use **How to use → Save compatible pack** to save without compression. For the original Studio build, choose **Classic** with motion on before using that button to get LPR1. Before rolling back to the original Studio build, also set **Scene → From pack** in each library. An explicit scene override requires quick-v7. **From pack** keeps the prior settings format.

With **From pack**, the original **Visitors** choice keeps the previous quick-v1 through quick-v5 settings format, depending on the other options in use. Other casts write quick-v6. Before going back to a version that understands quick-v5, save **Visitors** in each affected library. For a quick-v4 build, also save **Game details**. Recovery skips all optional cast loading and keeps the saved preferences intact.

## Where the people come from

Launchiine borrows the current profile's portrait texture from the user button when available. The portrait rides on an animated figure in the foreground. The bundled visitors and heroes are original illustrations. No extra accounts are queried, no portraits are exported and no community posts are fetched. Picture bubbles are local reactions. The plaza includes no spoken chat or autoplay video.

For Nintendo's 3D Miis and original plaza, open **ZL → System apps → WaraWara Plaza** and follow the handoff to Nintendo's menu. Its own grid and title limit apply there. Launchiine has its own grid and draws its own second screen.

[Cemu 2.6's account service](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/nn_act/nn_act.cpp#L376-L381) leaves the portrait function unimplemented. A zero-byte account image is expected there. This is separate from the resources that games using a Mii renderer may require. No system files are required to use this view.

## Performance and recovery

- Each themed plaza uses one 768 × 432 backdrop and one small prop. That backdrop has 36% fewer pixels than the original 960 × 540 courtyard and can look a little softer on a large TV. The console reuses the plaza animation clock and draws pre-rendered sprites. It never loads a Blender model. See the [rebuild instructions](../extras/plaza/README.md#rebuild-from-the-launchiine-repository).
- The renderer prepares at most one new plaza sprite per frame after the grid becomes interactive. After the first visit it can reuse the textures. A missing background disables the affected view and leaves the normal controls available.
- Custom artwork loads in one background read per menu session, only after a plaza opens with that option. The reader caps the file at 196,768 bytes and verifies its header, size, checksum, fixed texture dimensions and visible pixels before rendering. Switching casts keeps the current group visible until the next group is ready.
- The plaza places 30 small visitors under five floating tiles. The optional grid layer adds six. The number of visitors does not grow with library size. Missing icons are skipped until the grid has uploaded them.
- The gallery reuses the full-size details cover. Its four side slots use existing cached artwork, with at most one new thumbnail upload per refresh. It falls back to the game icon. Neighbor slots stop at the edge of the list. A missing side image can stay blank until the cache is filled.
- Scene assets and a previously prepared details buffer can remain in memory until restart. Switch views only after the initial warm-up when comparing smoothness. Hiding the plaza stops its drawing work.
- To regenerate the embedded art, run `node tools/themes/courtyard.mjs`, `node tools/themes/visitors.mjs` `node tools/themes/heroes.mjs` and `node tools/themes/plaza.mjs` with Node, rsvg-convert and ImageMagick 7 available.

## Before daily use

On your console, compare Game details and Living plaza with the same user, USB drive, theme and audio settings. Check the [diagnostics](performance.md) after the library settles. Navigate a full page, a short last page, a folder and a search. Swap the screens twice, open and cancel a dialog, then close a known working game normally. Check that the same game is selected. Verify the active user's portrait after changing accounts. If motion feels uneven or controls lag, choose Game details and compare again.

## Asset delivery measurements

| Asset | Before | Compact build |
| --- | ---: | ---: |
| Three embedded plaza backdrops | 219,449 B | 108,710 B |
| Backdrops including three props | 254,971 B | 144,232 B |
| Menu executable in local release configuration | 4,532,667 B | 4,422,932 B |
| Six extracted eight-person presets | 1,180,584 B | 480,667 B |
| Eight-person Market Day browser export | 196,768 B | 85,971 B |

The presets are 59% smaller **after extraction**. The previous ZIP and embedded editor catalog already compressed their contents. Savings apply to installed file size and the number of file bytes the loader requests. They do not predict the download size, console startup time or final GPU texture size.

The three opaque PNGs now index the same colors. All 995,328 pixels matched the previous renders. With host libgd on Linux arm64, median decode and conversion for each background fell from 3.48–4.00 ms to 1.75–1.81 ms across 100 alternating samples per image after four warmups.

On an M1 Pro Mac with system zlib, validation of already loaded eight-character packs took a median 0.010 ms for LPR2 and 0.278 ms for LPR3 with decompression. The corresponding P95 values were 0.021 and 0.594 ms. These figures use 720 samples per format across six sets and exclude storage and GPU work. Compressed input and decoded output briefly coexist on the worker. They each have a 196,768-byte upper bound, plus allocation alignment and zlib state. The compressed buffer is released before texture upload. No decompression runs on idle frames.

### Raw and compressed packs in Cemu

A second series tested the same Lantern Lane scene and cast in Cemu 2.6 on the Mac with 300 fixtures. Each run sampled 60 idle, 60 navigation and 80 dialog intervals. Cold and warm refer to the launcher icon cache. All five runs passed both simulated returns, cancellation, refused launch and clean exit.

| Build and pack | Cache | Idle FPS | Navigation FPS | Dialog FPS | Longest navigation interval | Max navigation work before sync |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Previous build, LPR2 | Cold | 59.1 | 29.3 | 47.8 | 1,018 ms | 8.5 ms |
| Compact build, LPR2 | Cold | 14.6 | 15.1 | 33.4 | 1,017 ms | 15.9 ms |
| Compact build, LPR3 | Cold | 60.1 | 20.2 | 57.3 | 1,017 ms | 12.0 ms |
| Compact build, LPR2 | Warm | 60.1 | 60.1 | 57.3 | 19.5 ms | 8.5 ms |
| Compact build, LPR3 | Warm | 60.2 | 60.1 | 55.9 | 18.7 ms | 8.3 ms |

Cold navigation included one-second stalls with both pack formats and the previous build. The timing gap exceeds the application's measured work before display synchronization. Its cause is unresolved. These short, variable runs cannot establish a frame-rate gain or predict physical hardware performance. Cold Cemu launch results should be compared again on hardware. The production build also loaded all three themed backgrounds with browser exports, restored the still choice with both formats and showed visitors for a truncated file.

## Scene performance samples

Cemu 2.6 on macOS with Vulkan, 300 numbered titles, Classic grid, Midnight, fast startup, motion and both audio paths. All rows used the same instrumented build, companion view and eight residents exported from Studio. Each run sampled 60 idle, 60 navigation and 80 dialog intervals and checked two simulated foreground returns, cancellation and a refused launch. These are short emulator samples. A real game, the physical GamePad and the USB drive still need console testing.

| Scene | Icon cache | Idle FPS | Navigation FPS | Dialog FPS | Dialog P95 ms | Slowest dialog interval ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Classic | Cold | 60.1 | 60.1 | 56.6 | 18.4 | 99.8 |
| Market Day | Cold | 60.1 | 60.1 | 56.6 | 19.8 | 99.8 |
| Sky Islands | Cold | 60.1 | 60.1 | 56.6 | 17.1 | 99.8 |
| Lantern Lane | Cold | 60.1 | 60.1 | 54.7 | 18.5 | 152.6 |
| Lantern Lane | Warm | 60.1 | 60.1 | 56.6 | 17.1 | 99.8 |

All four scenes had at least one visible dialog hitch. The longest interval occurred during the cold Lantern Lane sample. Its warm repeat matched Classic. These samples do not isolate the cause. The production build separately reached the interactive grid in 490–571 ms across the three themed packs and a still Lantern Lane pack with the Light theme. The menu executable grew by about 255 KiB. Hiding the plaza avoids rendering work but leaves embedded assets in the executable.

On the Mac, the offline Studio HTML shrank from 1.60 MB to 0.99 MB. Across eight measured loads per version in headless Chromium at 1280 × 880, the median time from navigation to a populated picker fell from 124.2 to 35.2 ms. The new page took 49.7 ms including preview image decoding. These browser timings describe the editor only.

## Original visitor performance samples

These short runs used Cemu 2.6 on macOS with Vulkan, two separate unobscured windows, 300 numbered titles, Classic, Midnight, fast startup, grid motion and both audio paths. Cold and warm refer to the Launchiine icon cache. The baseline and both-screen plaza used the same lifecycle executable. These samples preceded a final nameplate position adjustment. The uninstrumented package was tested separately. The portrait check used a disposable build with a synthetic account icon and selected four distinct tiles using injected pointer coordinates on channels 1–4. This extra test checks the on-screen routing. It cannot test the sensor bar or radio. No personal data or console system files were used.

| View | Cache | Interactive ms | Idle FPS | Navigation FPS | Dialog FPS | Idle work P95 ms | Navigation work P95 ms | Dialog work P95 ms | Worst interval ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Game details | cold | 574 | 60.1 | 60.1 | 57.3 | 0.58 | 4.35 | 2.94 | 85.8 |
| Plaza on both screens | cold | 609 | 60.1 | 57.2 | 57.3 | 1.23 | 4.96 | 4.58 | 86.2 |
| Plaza with synthetic portrait | cold | 653 | 59.1 | 60.1 | 56.6 | 2.05 | 4.87 | 4.22 | 99.8 |
| Game details | warm | 594 | 60.1 | 60.1 | 57.3 | 0.59 | 4.25 | 3.00 | 83.8 |
| Plaza on both screens | warm | 655 | 60.1 | 60.1 | 56.6 | 0.79 | 4.20 | 3.05 | 102.9 |

The driver measured 60 idle, 60 navigation and 80 dialog intervals. Work ends before the wait for display sync. The worst interval includes that wait. Short samples are sensitive to shader compilation, focus and host load. Earlier runs with overlapping emulator windows showed intermittent stalls even with decoration off. These observations do not isolate a cause or predict console frame rates. See [the lifecycle procedure](cemu.md) to reproduce the comparison.
