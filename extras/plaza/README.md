# Launchiine Plaza Studio

Pick up to eight residents for the living plaza. The **plaza-studio** download from a successful Launchiine Build contains `Plaza Studio.html` and six ready-made packs. Open the HTML file on your computer after extracting the download. It works offline with JavaScript enabled.

## Make a mix

Click a character to add or remove it. The order you choose becomes the order in the pack. Click **Use all 8** for a complete set, **Shuffle** to mix the library, or the arrow to undo. Click the lineup name to return to the preview. Choose **Save pack** before closing the page. Reopening the file restores the starter mix.

| Set | Folder | Some of the visitors |
| --- | --- | --- |
| Market Square | `packs/town` | A street mime, a chef and a sunflower grower |
| Pet Parade | `packs/animals` | A corgi, a highland cow and a penguin |
| Storybook Court | `packs/kingdom` | A knight, a princess and a court jester |
| Winter Festival | `packs/festival` | An ice skater, a gingerbread baker and a caroler |
| Wild Trails | `packs/woodland` | A fox, a barn owl and a sea otter |
| Fantasy Arcade | `packs/arcade` | A toy robot, a witch and a dinosaur costume |

## Use a pack

1. Use a Launchiine build that offers **Plaza residents → My character pack**. The optional art download contains no launcher or plugin.
2. With the console off, choose the saved file or one ready-made `residents.lpr`. To keep a previous custom pack, move it aside first. Copy just the chosen file to `wiiu/launchiine/residents.lpr` on the SD card. Remove any browser-added suffix such as ` (1)`.
3. Start Launchiine. From the grid, flick the right stick up or choose **ZL → Library and layout → Change view**. Select **Plaza residents → My character pack**. Choose **Living plaza on second screen** to keep the grid on the GamePad.
4. Select **Visitors** to switch back. Restart the menu after changing the file. Launchiine falls back to Visitors if a file is missing or corrupt.

One shared custom file is available at a time. Each library can choose whether to use it. The preview park is part of Studio. Your console keeps its chosen theme, stage and animations. Each character uses one pose rendered in Blender. Launchiine moves the sprites around the plaza. The console never loads the 3D models. An eight-character file is 196,764 bytes.

## Artwork credits

Gobkit / Alsomind Tech Co., Ltd. published the 48 source models in its [free library](https://gobkit.com/freebies) under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The [artist manifest](https://gobkit.com/api/free) lists the individual licenses. See `catalog.json` for exact model URLs, SHA-256 digests, camera angles and positions in the walk cycle. These renders use custom lighting, framing and ground shadows.

## Rebuild from the Launchiine repository

From the repository root, use Node 22 or newer to build the HTML from the included packs. Neither a model download nor Blender is needed for this step. Pick a new output filename each time.

```sh
node tools/themes/build-plaza.mjs "Plaza Studio.html"
node tests/test_plaza_studio.mjs
CXX=clang++ tests/run.sh residents
```

To recreate the artwork, use a separate Python 3.11 environment with Blender's `bpy==4.5.3` and `numpy==1.26.4`, Node 22.2 or later, ImageMagick 7 and curl. The optional command below downloads missing GLBs from Gobkit and checks their hashes. Omit `--fetch` to use only cached models. Pick a new output directory. Inspect any differences before updating the shipped packs. Rendering can vary across platforms.

```sh
python3 tools/themes/render-residents.py --fetch build/models build/new-packs
```
