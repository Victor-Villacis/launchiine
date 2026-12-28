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

Open **ZL → Library and layout → Change view → Plaza residents**. Flicking the right stick up opens **Change view** directly. The menu marks the saved cast. If you started in Game details or Gallery, pick **Living plaza on second screen**, **Plaza behind grid + details** or **Plaza on both screens** after picking a cast. Your Classic, Rows or Covers layout stays in place.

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

Mix animals, townspeople and fantasy characters on a computer. Open `Plaza Studio.html` in the **plaza-studio** Build artifact, pick one to eight residents and click **Save pack**. Or choose a complete set from the download. See [pack instructions and source credits](../extras/plaza/README.md).

![Plaza Studio showing a custom lineup with two open slots](screenshots/plaza-studio.png)

The themed backdrop above is a preview. Below, the same six residents plus the chef and jester appear around 300 synthetic titles in Cemu. Each character has one pre-rendered pose and uses the existing plaza movement. Studio leaves the console executable unchanged.

![Custom mix running in Cemu](screenshots/plaza-studio-cemu.png)

### Build a custom pack on a computer

Start with one to eight static PNGs you created or have permission to use, ideally full-body characters on a transparent background. Use Node 22.2 or later and ImageMagick 7 with the `magick` command available. From the repository root on your Mac, run the following with your own filenames.

```sh
node tools/themes/pack-residents.mjs --output "$HOME/Desktop/residents.lpr" \
  "$HOME/Pictures/pilot.png" "$HOME/Pictures/explorer.png"
```

Each PNG can use up to 16 MiB and 8,388,608 pixels, with a 4,096-pixel limit per side. The tool scales proportionally to fit 64 × 90, centers the artwork horizontally and leaves six transparent rows beneath the feet. Draw the subject close to the bottom of the source image to avoid floating characters. The input files stay unchanged. Use `--force` only to replace a previous output file.

Build in an existing local directory. The default safe output operation needs a filesystem that supports hard links. When you are ready to install your own art, copy just `residents.lpr` to `wiiu/launchiine/residents.lpr` with the console off. Restart the menu after changing the pack, then choose **My character pack**. If the pack is missing or damaged, a notice appears and the regular visitors remain available. Choose **Visitors** to stop using it.

### Compatibility

The original **Visitors** choice keeps the previous quick-v1 through quick-v5 settings format, depending on the other options in use. Other casts write quick-v6. Before going back to a version that understands quick-v5, save **Visitors** in each affected library. For a quick-v4 build, also save **Game details**. Recovery skips all optional cast loading and keeps the saved preferences intact.

## Where the people come from

Launchiine borrows the current profile's portrait texture from the user button when available. The portrait rides on an animated figure in the foreground. The bundled visitors and heroes are original illustrations. No extra accounts are queried, no portraits are exported and no community posts are fetched. Picture bubbles are local reactions. The plaza includes no spoken chat or autoplay video.

For Nintendo's 3D Miis and original plaza, open **ZL → System apps → WaraWara Plaza** and follow the handoff to Nintendo's menu. Its own grid and title limit apply there. Launchiine has its own grid and draws its own second screen.

[Cemu 2.6's account service](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/nn_act/nn_act.cpp#L376-L381) leaves the portrait function unimplemented. A zero-byte account image is expected there. This is separate from the resources that games using a Mii renderer may require. No system files are required to use this view.

## Performance and recovery

- The renderer prepares at most one new plaza sprite per frame after the grid becomes interactive. After the first visit it can reuse the textures. A missing background disables the affected view and leaves the normal controls available.
- Custom artwork loads in one background read per menu session, only after a plaza opens with that option. The reader caps the file at 196,764 bytes and verifies its header, size, checksum, fixed texture dimensions and visible pixels before rendering. Switching casts keeps the current group visible until the next group is ready.
- The plaza places 30 small visitors under five floating tiles. The optional grid layer adds six. The number of visitors does not grow with library size. Missing icons are skipped until the grid has uploaded them.
- The gallery reuses the full-size details cover. Its four side slots use existing cached artwork, with at most one new thumbnail upload per refresh. It falls back to the game icon. Neighbor slots stop at the edge of the list. A missing side image can stay blank until the cache is filled.
- Scene assets and a previously prepared details buffer can remain in memory until restart. Switch views only after the initial warm-up when comparing smoothness. Hiding the plaza stops its drawing work.
- To regenerate the embedded art, run `node tools/themes/courtyard.mjs`, `node tools/themes/visitors.mjs` `node tools/themes/heroes.mjs` and `node tools/themes/plaza.mjs` with Node, rsvg-convert and ImageMagick 7 available.

## Before daily use

On your console, compare Game details and Living plaza with the same user, USB drive, theme and audio settings. Check the [diagnostics](performance.md) after the library settles. Navigate a full page, a short last page, a folder and a search. Swap the screens twice, open and cancel a dialog, then close a known working game normally. Check that the same game is selected. Verify the active user's portrait after changing accounts. If motion feels uneven or controls lag, choose Game details and compare again.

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
