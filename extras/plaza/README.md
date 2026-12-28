# Launchiine Plaza Studio

Choose a scene and up to eight residents for the living plaza. The optional **plaza-studio** ZIP from a matching Launchiine release or successful Build contains `Plaza Studio.html` and six ready-made packs. Open the HTML file on your computer after extracting the download. It works offline with JavaScript enabled.

## Make a mix

Use the arrows to switch between Market Day, Sky Islands, Lantern Lane and Classic. The **Motion** button freezes the scenery and walkers together. The preview starts paused if your device requests reduced motion.

Search for a character or select a set to narrow the grid. Click a character to add or remove it. The order you choose becomes the order in the pack. Click **Use all 8** for a complete set, **Shuffle** to mix the library, or the arrow to undo. Click the lineup name to return to the preview. Choose **Save pack** before closing the page. Studio starts fresh each time. **Open pack** restores a saved Studio cast, scene and motion choice. It accepts the included characters only. The console can also use custom art made with the PNG packer.

| Set | Folder | Some of the visitors |
| --- | --- | --- |
| Market Square | `packs/town` | A street mime, a chef and a sunflower grower |
| Pet Parade | `packs/animals` | A corgi, a highland cow and a penguin |
| Storybook Court | `packs/kingdom` | A knight, a princess and a court jester |
| Winter Festival | `packs/festival` | An ice skater, a gingerbread baker and a caroler |
| Wild Trails | `packs/woodland` | A fox, a barn owl and a sea otter |
| Fantasy Arcade | `packs/arcade` | A toy robot, a witch and a dinosaur costume |

## Use a pack

1. Use the launcher from the same release or Build as this Studio download. The optional art ZIP contains no launcher or plugin. For an earlier version, follow the compatibility instructions below.
2. With the console off, choose the saved file or one ready-made `residents.lpr`. To keep a previous custom pack, move it aside first. Copy just the chosen file to `wiiu/launchiine/residents.lpr` on the SD card. Remove any browser-added suffix such as ` (1)`.
3. Start Launchiine. From the grid, flick the right stick up or choose **ZL → Library and layout → Change view**. Select **Plaza setup → My character pack**. Leave **Scene** set to **From pack** or pick another backdrop here. Choose **Living plaza on second screen** to keep the grid on the GamePad.
4. Select **Visitors** to switch casts or **Game details** to turn off the plaza. Restart the menu after changing the file. Launchiine falls back to Visitors if a file is missing or corrupt.

One shared custom file is available at a time. Each library can choose whether to use it. The console keeps your grid theme. The TV leaves more room around the game tiles and uses one moving prop per themed scene. The grid-only background shows just the walkers. Turning off **Grid animation** always stops plaza motion. Each character uses one pose rendered in Blender. Launchiine moves the sprites around the plaza. The console never loads the 3D models. The backdrop is already in the launcher. The pack contains only the characters, a scene number and motion setting.

## Compression and older launchers

**Save pack** and the six presets use lossless LPR3 compression. Studio keeps the older format if compression is unavailable or would increase file size. The largest accepted pack is 196,768 bytes. You can keep using existing LPR1 and LPR2 packs without conversion.

To use an older build, open your Studio pack or a preset in this editor and choose **How to use → Save compatible pack**. The first Worlds build understands the resulting LPR2 pack. For the original Studio build, choose **Classic** with motion on before saving a compatible pack. That produces LPR1. Before rolling the launcher back to the original Studio version, also set **Plaza setup → Scene → From pack** in each library.

To check the extracted files on a Mac, run `shasum -a 256 -c SHA256SUMS` inside the extracted folder. The checksums detect transfer errors. Keep the full ZIP on the computer. Only one `residents.lpr` goes on the card.

## Artwork credits

Gobkit / Alsomind Tech Co., Ltd. published the 48 source models in its [free library](https://gobkit.com/freebies) under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The [artist manifest](https://gobkit.com/api/free) lists the individual licenses. See `catalog.json` for exact model URLs, SHA-256 digests, camera angles and positions in the walk cycle. These renders use custom lighting, framing and ground shadows.

The scenes use CC0 models from Grab3D's [village](https://grab3d.com/kits/cozy-houses-village/), [sky islands](https://grab3d.com/kits/cozy-sky-islands/) and [night market](https://grab3d.com/kits/cozy-night-market/) collections. See `worlds/sources.json` in the repository or `world-models.json` in the download for individual model pages, source digests and render settings.

## Rebuild from the Launchiine repository

From the repository root, use Node 22 or newer to build the HTML from the included packs. Neither a model download nor Blender is needed for this step. Pick a new output filename each time.

```sh
node tools/themes/build-plaza.mjs "Plaza Studio.html"
bash tests/ship_plaza.sh "$PWD/plaza-output"
```

The second command uses a C++17 compiler and zlib to test the generated files. It stages the editor, six compact presets, credits and checksums in a new directory. The repository keeps the original LPR1 files as reference fixtures.

To recreate the artwork, use a separate Python 3.11 environment with Blender's `bpy==4.5.3` and `numpy==1.26.4`, Node 22.2 or later, ImageMagick 7 and curl. The optional command below downloads missing GLBs from Gobkit and checks their hashes. Omit `--fetch` to use only cached models. Pick a new output directory. Inspect any differences before updating the shipped packs. Rendering can vary across platforms.

```sh
python3 tools/themes/render-residents.py --fetch build/models build/new-packs
```

To rebuild the optional scene art from Grab3D, add `rsvg-convert` and `cwebp` to that environment. The command checks the cached or downloaded source files before loading them in Blender. Compare the resulting WebP files with `extras/plaza/worlds` and the PNGs with `data/images`.

```sh
python3 tools/themes/render-worlds.py --fetch build/world-models build/new-worlds
```
