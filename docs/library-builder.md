# Build an offline library on a Mac or PC

The normal grid and **Installed games & apps** use titles discovered by the console. A separate `library-v1.tsv` adds searchable GameTDB editions, alternate names, filters and an optional inventory of installer packages. The index contains metadata and folder names. It contains no games, artwork, tickets, saves, keys or accounts. Keep personal indexes and inventories out of public repositories and release archives.

## Prepare the inputs

Use Python 3.9 or newer. No extra libraries or online requests are needed during compilation. Work from local copies on your computer and use a fresh output filename for each build.

1. Obtain the [GameTDB Wii U catalog](https://www.gametdb.com/wiiutdb.zip?LANG=EN). Save the ZIP as downloaded.
2. For Wii, GameCube, WiiWare and additional legacy entries, also obtain the [GameTDB Wii and GameCube catalog](https://www.gametdb.com/wiitdb.zip?LANG=EN&FALLBACK=TRUE&WIIWARE=TRUE&GAMECUBE=TRUE).
3. Optionally save the [WiiUBrew title database](https://wiiubrew.org/wiki/Title_database) page as HTML. The compiler reads the ID and product columns from this local copy. Only unambiguous game mappings get a Wii U title ID. Product codes can refer to multiple editions.
4. To populate **SD installers**, choose a saved CSV inventory or a local copy of the package folders. The compiler reads one source per build. Without either, the collection is empty.

## Compile

From the repository root, replace the example paths with your local filenames. Only `--wiiu` and `--output` are required.

```sh
python3 -B tools/build_library.py \
    --wiiu "$HOME/Downloads/wiiutdb.zip" \
    --wii "$HOME/Downloads/wiitdb.zip" \
    --title-map "$HOME/Downloads/Title database - WiiUBrew.html" \
    --installers "$HOME/Downloads/installers.csv" \
    --output "$HOME/Downloads/library-v1.tsv"
```

The compiler prints the total row count, inventory count, byte size and CRC32. The file is published only after the build completes. The target directory must already exist on a local filesystem that supports hard links. A preexisting file is preserved. Run `python3 -B tests/test_build_library.py` for a self-contained check.

For a later deployment, place the generated file at `sd:/wiiu/launchiine/library-v1.tsv`. Keep the name exact. The inputs can stay on the computer. Restart the menu after replacing an index. **Refresh GameTDB** and a new installed-title scan serve different purposes and do not rebuild this file. Recompile when the installer list or source catalog changes.

## Installer sources

For `--installers`, use UTF-8 CSV with **Title ID** and **Installer folder** headers. Either 16 hexadecimal digits or two groups of eight separated by a hyphen are accepted. The folder is the exact single directory name underneath `install/`. Optional fields are **Product** (four-character product code), **Title**, **Original platform**, **Region**, **Genre**, **Publisher** and **Content**. Duplicate folders or package IDs, conflicting products and invalid names fail the build. Keep one version per title ID. A game and its update have distinct IDs and remain separate.

```csv
Title ID,Installer folder,Title,Product,Original platform,Content
00050000-FA000001,Fixture 001,Fixture 001,Z001,Wii U,Game
0005000E-FA000001,Fixture 001 update,Fixture 001 update,Z001,Wii U,Update
```

Alternatively replace `--installers` with `--install-dir "$HOME/Library-copy/install"`. Each visible subdirectory must contain a regular `title.tmd`. The compiler reads the eight-byte Wii U title ID at offset `0x18c` and uses the title map for matching. Unmatched folders remain searchable using their directory names. This only identifies packages. It does not inspect game files, confirm completeness, establish ownership or install software.

## Understand the results

- GameTDB counts editions and regions independently. The Wii catalog can include custom titles, homebrew and channels. Coverage varies by release. Empty years, player counts, genres and publishers stay unknown. Player filters use the local player count from GameTDB.
- Regional aliases require matching catalog, type, product family, publisher and genre set with release years within two years of one another. Localized names also come from each edition's locale records. Aliases affect search only.
- A compatible unambiguous inventory match adds the installer folder to the corresponding Wii U row. An ambiguous product, an unmapped package or a separate update can add a standalone inventory row. The three search scopes may overlap. Adding an installer can therefore leave the overall row count unchanged.
- Launchiine binds the current console inventory separately. A catalog row never proves that a game is installed. An installer entry describes the last inventory, which can be out of date. Only a current console title can enter the normal launch checks.
- Wishlist keys identify particular editions. A refreshed index may omit a saved edition or assign a different key when a previously unknown package is identified. Keep the original index until you verify the new results.

## File format

The first UTF-8 line is `LUI1`, row count, installer count and an eight-digit hexadecimal CRC32 of all remaining bytes, separated by tabs. Each row ends with LF and has 14 tab-separated fields in this order.

1. Stable key with namespace `U:` for Wii U, `W:` for Wii and GameCube, or `T:` for a package title ID
2. Wii U title ID when known
3. Raw GameTDB ID
4. Display title
5. Platform
6. Region
7. Release year
8. Local player count
9. Comma-separated genre list
10. Publisher
11. Alternate names separated by `|`
12. Kind, including separate updates
13. Installer folder if present
14. Search-normalized title and aliases separated by `|`

Limits are 24,000 entries, 12 MiB for the whole file, 8,192 bytes per row and 255 bytes per installer directory name. The checksum detects accidental damage. Use trusted source files.
