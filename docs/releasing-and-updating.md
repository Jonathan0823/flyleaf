# Releasing and updating Flyleaf (Sticky)

## Cut a release

1. Set `version` under `[flyleaf]` in `platformio.ini` (for example `0.1.0`). This is the Flyleaf version the updater compares. Leave `[crosspoint]` alone: plugin catalogs depend on it.
2. Write the release notes in `docs/releases/v<version>.md` (for example `docs/releases/v0.3.0.md`): what changed for the reader, not the PR titles. The workflow puts them at the top of the GitHub release, with GitHub's generated PR list below. Without the file, only the generated list is published (fine for an RC).
3. Commit and merge to `main`.
4. Tag and push: `git tag v0.1.0 && git push origin v0.1.0`.

The release workflow (`.github/workflows/release.yml`) builds `sticky-gh_release`, checks that the tag minus its `v` equals the `[flyleaf]` version exactly, and publishes `flyleaf-<version>-sticky.bin` plus a `.sha256` file. A tag containing `-` is published as a pre-release, which the Wi-Fi updater ignores by default (it reads `releases/latest`). Turn on **Settings → System → Include pre-releases** to have it offer the newest release including pre-releases, for testing RCs without a PC.

A pre-release tag therefore needs a matching version. For `v0.1.0-rc1`, set `[flyleaf] version = 0.1.0-rc1` first, or CI refuses to publish.

To test the pipeline without publishing, run the workflow by hand (workflow dispatch). It only uploads a CI artifact.

## Update as a reader

- **Wi-Fi:** Settings, Check for updates. It shows the current and new version, then installs. Bluetooth is stopped first.
- **SD card:** download `flyleaf-<version>-sticky.bin` from the release page and copy it to the SD card (any folder). Open Settings, SD firmware update, pick the file and confirm. The file is size-checked, image-validated (header, checksum, SHA-256 trailer) and board-tag checked before anything is written, and checked again at flash time. A truncated file or an image for another board is rejected.
- **USB (recovery):** plug into a PC and run `pio run -e sticky-gh_release -t upload` (or `-e sticky` for a dev build).

The first Flyleaf release must be installed by USB or SD card. Existing devices run dev builds based on CrossPoint 2.0.0, which is higher than 0.1.0, so the Wi-Fi updater would not offer it. Wi-Fi updates work from the first release onward.

## Findings (code review, not device-tested)

- **SD update accepts the release file.** `SdFirmwareUpdateActivity` lists any `.bin` and runs `firmware_flash::validateImageFile`: size against the next OTA slot (0x640000, from `partitions.csv`), chip id, segment checksum, SHA-256 and the embedded board tag (`CROSSPOINT-BOARD-V1:sticky;`). The Sticky build embeds that tag via `FirmwareBoardTag.cpp`. No fix needed.
- **Power-on recovery mode is not excluded on the Sticky.** The gate in `src/main.cpp` only excludes Paper Mono and Picco. It needs a wake from sleep by the power button with the Up button held (Down only on X4 Pro and Classic). It does not trigger on a cold boot or USB power-up. Whether the Sticky has a usable Up button and reaches this path is unverified on hardware (owner check).
- **App rollback is enabled in the prebuilt SDK config.** `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` and `CONFIG_APP_ROLLBACK_ENABLE=y` (anti-rollback off) in the pioarduino esp32s3 libs. The project does not override either option in `custom_sdkconfig`. Arduino marks the new app valid at startup unless `verifyRollbackLater()` is overridden, and the project does not override it. A new image that crashes before Arduino init should fall back to the previous slot. One that boots far enough to be marked valid but is broken will not, so USB stays the last resort. Nothing was changed in the bootloader, partitions, eFuses or secure boot.
