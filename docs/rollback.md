# Prepare an earlier Launchiine build offline

Keep the exact ZIP from a build that worked on your console, plus its version and **independently recorded ZIP SHA-256**. Use the release asset digest or a trusted build receipt saved when you qualified the beta. A digest computed now from a damaged or unfamiliar ZIP cannot establish its origin. A successful check verifies the supplied bytes against your record. It cannot prove that a build works on hardware.

## On the computer

Keep the archive in a local writable folder, away from SD cards, network shares, mounted devices and sync services. The script rejects symlinks and common device mount paths. It cannot recognize every custom mount. No console, launcher or network connection is needed.

From the repository, replace the sample tag and paste the expected 64 hexadecimal digits in place of the placeholder.

```sh
python3 -B tools/prepare_rollback.py v1.2.3 "$HOME/Downloads/launchiine-v1.2.3.zip" \
  --sha256 'PASTE_TRUSTED_ZIP_SHA256_HERE'
```

Use a numeric release tag such as `v1.2.3` or a lowercase Git commit prefix of 7–40 hex digits such as `45ce376`. The exact file name must be `launchiine-<version>.zip`. The supplied version identifies the ZIP by its name. The digest binds it to the trusted record. Keep the full commit in your records for short beta names.

The tool verifies the ZIP, checks the same fixed member paths and binary headers as the release updater, and rereads the extracted files. It creates **`rollback-<version>/` beside the ZIP**. No existing folder is reused. The folder contains `men.rpx`, `launchiine_helper.wps` and a human-readable `receipt.txt` with both hashes and sizes. This is a manual recovery kit. Keep the receipt on the computer. There is no updater manifest or automatic installation.

If preparation stops, leave any incomplete folder alone. Copy the trusted ZIP to a fresh local directory and run the check again. Require a successful exit and a receipt ending in `Verified pair complete.` before using the files. To recheck them on macOS from the prepared directory, run `shasum -a 256 men.rpx launchiine_helper.wps` and compare both hashes to the receipt.

## If a console update or menu handoff stopped midway

These are manual recovery steps for the standard Aroma environment. The preparation script never performs them. **Fully power off first.** Leave the USB library connected to the console. Do not edit NAND, system titles, saves or boot modules.

1. Preserve copies on the computer of the current and disabled menu files, the helper, `wiiu/launchiine/restore-men.txt` and the complete `wiiu/launchiine/update/` directory where present. Keep their original paths distinguishable. Stop if you cannot identify the active environment or the files belong to another installation.
2. Disable the Launchiine helper by moving `wiiu/environments/aroma/plugins/launchiine_helper.wps` out of the active plugins directory. Move the Launchiine `wiiu/environments/aroma/men.rpx` aside too. Preserve each file separately. Never overwrite either menu filename.
3. Resolve the relevant interruption below while the helper stays disabled. For a return to the regular Wii U Menu through Aroma, leave both Launchiine components out. Restore any preexisting setup you saved before testing.
4. To restore Launchiine instead, make sure the destinations are empty and the interrupted handoff is resolved. Copy the verified helper to `wiiu/environments/aroma/plugins/launchiine_helper.wps` first, then the matching `men.rpx` to `wiiu/environments/aroma/men.rpx` last. Read both back and compare their SHA-256 values to the receipt. If either copy fails or a digest differs, move both components out of the active paths before rebooting. Keep the original files separate.
5. Safely eject before starting the console. Check the normal menu, USB library and a known-working game before testing a handoff. Keep the known-good ZIP and receipt. See [startup recovery](recovery.md) for separate startup markers and previous settings. An older build may not understand settings saved by a newer one.

### Interrupted update

The updater moves the old menu to `update/previous.rpx`, then the old helper to `update/previous.wps`. It activates the new helper before the new menu. A failure can leave only one previous file or components from different versions. Preserve the entire staged directory off the card before moving it aside. Never build a pair by guessing from timestamps, filenames or the presence of a manifest. Use both files from one verified kit.

### Interrupted original-menu handoff

The helper reads `wiiu/launchiine/restore-men.txt` to rename `men.rpx.launchiine-off` back to `men.rpx` in the same environment. If both names exist, neither exists, or the marker points elsewhere, keep the helper disabled and preserve the evidence. Do not let a stale marker reactivate the wrong build. For a deliberate manual replacement after identifying the correct environment, move the preserved marker and disabled menu out of their active paths before copying the new pair. Leave unrelated files alone.
