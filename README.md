<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/wadamesh-readme-dark.svg">
    <img alt="WADAMESH" src="assets/wadamesh-readme-light.svg" width="440">
  </picture>
</p>

<p align="center"><b>A real touchscreen UI for your mesh radio.</b> &middot; open source &middot; GPL-3.0</p>

Touch-UI [MeshCore](https://github.com/meshcore-dev/MeshCore) companion-radio
firmware for the **LilyGo T-Deck / T-Deck Plus**, **Heltec V4 + TFT** and other boards
(ESP32-S3).

An LVGL touch UI (map, chat, contacts, channels, settings) split out of
[meshcomod](https://github.com/ALLFATHER-BV/meshcomod). The app depends on a
MeshCore fork via PlatformIO `lib_deps`.

## Boards

See **[DEVICES.md](DEVICES.md)** for the full support matrix, install paths and
per-board status.

**One USB install on the T-Deck (Plus), ThinkNode M9, T-LoRa Pager, Heltec V4, Wio Tracker L2 and CrowPanel Advance 3.5 / 5.0.** In this
fork their app slots are 4.375 MB (the T-LoRa Pager's 4.875 MB; the T-Deck's,
Heltec V4's, V4-R8's and ThinkNode M9's 4.625 MB since beta_108, one more USB install for one on 4.5 MB), the extra taken from the map tile cache. A
standalone moves to the new layout only with the full merged image over USB
(the web flasher). Its user data (settings, contacts, channels, chats) is kept;
cached map tiles are cleared and fill again. Until then, an update over Wi-Fi
stops with "too big for this radio's slots: install once over USB".

- LilyGo T-Deck / T-Deck Plus: env `LilyGo_TDeck_companion_radio_touch` (stable)
- Heltec V4 + TFT + CHSC6x touch: env `heltec_v4_tft_companion_radio_usb_tcp_touch` (stable)
- Tanmatsu (ESP32-P4): built from `tanmatsu/` (ESP-IDF), ships via the Tanmatsu app store; [sideload guide](TANMATSU_SIDELOAD.md) for running your own build
- Elecrow ThinkNode M9: env `ThinkNode_M9_companion_radio_touch` (beta); [keyboard & d-pad guide](THINKNODE_M9_SHORTCUTS.md)
- RAK WisMesh Tap V2 (RAK3312): env `rak_tap_v2_companion_radio_touch` (beta)
- LilyGo T-Lora Pager: envs `tlora_pager_lr1121_companion_radio_touch` / `tlora_pager_sx1262_companion_radio_touch` (beta); [keyboard shortcuts](TLORA_PAGER_SHORTCUTS.md)
- Heltec V4-R8 + Expansion Kit V2: env `heltec_v4_r8_tft_companion_radio_usb_tcp_touch` (beta)
- LilyGo T-Display P4: built from `tdisplay_p4/` (ESP-IDF); AMOLED + SX1262 by default, with `WADA_P4_LCD=1` for TFT-LCD and `WADA_P4_LR2021=1` for LR2021 (beta). Releases and the flasher carry every combination, `tdisplay-p4[-lcd][-lr2021][-at]`; the LCD builds are not yet tested on hardware
- Seeed SenseCAP Indicator D1L: env `sensecap_indicator_companion_radio_touch` (experimental, community port, PR #682)
- Elecrow CrowPanel Advanced 10.1 (ESP32-P4): built from `crowpanel_p4_101/` (ESP-IDF), one image per board revision with `WADA_CP_REV=1.0|1.1|1.2` (experimental, not yet tested on hardware; requires an SX1262 in the wireless slot)
- Attaky Mesh Series: env `attaky_mesh_series_companion_radio_touch` (beta)
- Elecrow CrowPanel Advance 3.5: env `crowpanel_35_companion_radio_touch` (beta, hardware validation pending; requires an SX1262 in the expansion slot)
- Elecrow CrowPanel Advance 5.0: env `crowpanel_50_companion_radio_touch` (beta, hardware validation pending; requires an SX1262 in the wireless slot and the DIP switch set to it)
- Elecrow CrowPanel Advance 7.0: env `crowpanel_70_companion_radio_touch` (experimental, untested on hardware; the 5.0 build at 7 inches, with the same SX1262 slot and DIP switch)
- LilyGo T-Watch S3: env `t_watch_s3_companion_radio_touch` (experimental, community port, PR #904)
- M5Stack Cardputer Zero (Linux, Raspberry Pi CM0) + Cap LoRa-1262: built from `web/` with `-DWADA_ZERO=ON` (`web/zero/build.sh`, release archive `wadamesh-zero.tar.gz` from `scripts/build/zero-release.sh`), a native Linux app on the 1.9" LCD and keyboard that drives a MeshCore companion on the same Pi (community port, experimental); **[Cardputer Zero guide](CARDPUTER_ZERO.md)**

**Released boards** are listed in [`boards.json`](boards.json). A board entered there is built for every release, named in the release notes and offered by the MediaMesh Flasher; nothing else needs editing. `scripts/build/boards.py check` (run in PR CI) makes sure every option combination the flasher offers is a built image, every env exists, and the flasher's copy of the list is current (`python3 scripts/build/boards.py flasher` rewrites it).

## Architecture

This repo holds only the **app**: the `companion_radio` glue, the `ui-touch`
LVGL UI, each board's glue/variants, and `platformio.ini`. The **MeshCore
core is not vendored here**: it's pulled as a library via `lib_deps` from the
[`ALLFATHER-BV/meshcomod`](https://github.com/ALLFATHER-BV/meshcomod) monorepo
(the same repo as the non-touch firmware), pinned by a lean source-only `core-*`
git tag. The touch-app files this repo owns (TouchPrefsStore, WifiRuntimeStore,
the transports, …) are dropped from the lib via `-DMC_VENDORED_TOUCH_APP` so they
aren't compiled twice. The build is byte-identical to the original in-tree
meshcomod firmware.

Lua apps use the on-device SDK described in [LUA_APPS.md](LUA_APPS.md). For
WAV/MP3 playback, including a ready-to-sideload transport test app and exact SD
and internal-storage paths, see [AUDIO_PLAYBACK_TESTING.md](AUDIO_PLAYBACK_TESTING.md).
Region discovery, known-region management, and per-channel flood scopes are
described in [REGIONS.md](REGIONS.md). MeshCore Open TAK photos and voice are
covered in [VOX_PHOTOS.md](VOX_PHOTOS.md), and sending them on a second LoRa
frequency (MediaMesh, `radio2`) in [MEDIAMESH.md](MEDIAMESH.md). Updating a repeater's firmware over LoRa from
the SD card (Mike Carper's LoRa OTA) is in [LORA_UPDATE.md](LORA_UPDATE.md). The Remote ID
drone detector (app drawer > Drones) is in [DRONES.md](DRONES.md).
The Team app understands MeshCore TEAM users on the team channel: see [MESHCORE_TEAM.md](MESHCORE_TEAM.md).
Sharing a whole team setup in one QR code or Sound link is in [TEAM_SETUP.md](TEAM_SETUP.md).
Red light (night vision) is in [NIGHT_MODE.md](NIGHT_MODE.md).
The optional Find My network beacon during software power-off is in [FIND_MY.md](FIND_MY.md).
One-tap answers to alerts, reports, pins and watched reports are in [QUICK_REPLIES.md](QUICK_REPLIES.md).

Emoji reactions, shared with MeshCore Open, are in [REACTIONS.md](REACTIONS.md).

The full emoji set (every Noto emoji, as a file the standalone loads or downloads) is in [EMOJI.md](EMOJI.md).
Who heard your channel messages (repeaters and teammates) is in [MESSAGE_REACH.md](MESSAGE_REACH.md).
Home widgets for the team (nearest teammate, latest alert, mesh health) are in [HOME_TEAM.md](HOME_TEAM.md).
Word suggestions while typing are in [PREDICTIVE_TEXT.md](PREDICTIVE_TEXT.md).
Following your recorded track back to where it began is in [BACKTRACK.md](BACKTRACK.md).

## Mesh time sync

**Settings → Clock & time → Mesh time** is enabled by default. WadaMesh listens for timestamps in normal LoRa traffic and can set its clock offline. **Check mesh time now** evaluates the samples already heard, and `get clock.sync` in the device terminal reports the quorum and fresh sample count. A check sends no packets.

- With an empty trusted-key list, the default quorum is nine distinct sources from signed adverts and Public-channel messages. Public sender names are shared-channel labels that anyone on the channel can claim.
- With keys on the list, the default quorum is three distinct listed keys that send signed adverts. Add each full 64-character public key with `set clock.sync.trusted add <public-key>` and remove it with `set clock.sync.trusted remove <public-key>`. Choose the quorum with `set clock.sync.verified.samples <count>` when you provision fewer than three trusted nodes.
- Samples are eligible for two hours and must agree to within ten minutes of the median. The node retries after 30 minutes without consensus and checks again after seven days following a successful check. GPS, network, companion, and manual clock updates take precedence for the rest of that boot.

`set clock.sync.samples <count>` sets the unverified quorum. `set clock.sync.drift <seconds>` sets the correction threshold for a clock that already has a current source. The default edge mode can hear multiple sources through the same relay. `set clock.sync.mesh.edge off` makes the node collect from distinct paths it forwards.

## Pet Collar Hike Mode

The T-Deck and T-LoRa Pager can monitor up to two enrolled phones over Bluetooth. Turn on Bluetooth, then use the device Terminal or a USB/Wi-Fi companion connection for setup.

1. Run `pet phone 1 enroll`. In a BLE app such as nRF Connect, connect to **Pet Collar**. Use the displayed six-digit PIN if Bluetooth asks for it. Write the same six digits as text, with response, to characteristic `caa50002-a471-47ba-898a-f85af2612101` under service `caa50001-a471-47ba-898a-f85af2612101`. Check `pet phones` for the saved slot. Use slot `2` to enroll another phone.
2. Run `pet hike on` and reconnect the enrolled phone or phones to **Pet Collar**. A live encrypted connection to either phone counts as nearby. After both disconnect, the default grace period is 180 seconds. `pet hike timeout <seconds>` accepts 1–3600 seconds. `pet hike` shows the current state.
3. To send private lost check-ins, save the owner's KeymindCascade Companion as a contact and run `pet owner <full-public-key>`. Its saved contacts must include this collar and its lost responder must be enabled. While lost, WadaMesh tries a check-in once a minute and includes a GPS fix when one is current. Enable GPS on the collar if you want coordinates. The check uses the contact's saved path or direct radio range when the path is unknown.

During enrollment and Hike Mode, Bluetooth serves Pet Collar. Use the on-device Terminal, USB, or Wi-Fi for WadaMesh commands during that time. `pet hike off` returns Bluetooth to the normal companion service. `pet phone 1 forget` clears that enrollment slot. `pet owner off` clears the check-in destination.

## Offline map tiles

Builds with a microSD card expose a **Transfer** app for authenticated browser
uploads over the local Wi-Fi network. WadaMesh accepts unpacked 256x256 PNG XYZ
tiles in a `z/x/y.png` directory tree.

PNG raster tiles can also be packed as PMTiles v3 archives and copied to the
SD card as `maps/<name>/<name>.pmtiles`; the archive basename must match its
directory, e.g. `maps/osm/osm.pmtiles` or `maps/osm-light/osm-light.pmtiles`.
Enable **Tiles from SD card**, then pick the archive under **Map options → Map
file**; the choice is remembered across restarts. Without a saved choice the
`osm` archive is used if present, otherwise the first one found. Archives are
read-only; tiles missing from the selected archive still load from the
`maps/osm/z/x/y.png` or `/tiles/z/x/y.jpg` layouts and the normal Wi-Fi tile
fallback, and **Folder tiles only** turns archives off. JPEG and vector
PMTiles archives are not supported. An archive larger than 4 GB needs an exFAT
card (FAT32 cannot hold a file that size); any size works there.

Picking an archive moves the zoom into its range if it is outside. With
**Tiles from SD card** on, **Map options → Zoom: map levels only** limits the
zoom slider and +/- buttons to the levels the map actually holds: the selected
archive's zoom range, or with **Folder tiles only** every `z` folder of the
`maps/osm/z/x/y` and `tiles/z/x/y` trees.

To create a compatible pack with [QGIS](https://qgis.org/):

1. Add a map source whose licence and service terms explicitly permit offline
  or bulk use. A self-hosted source is also suitable. Do **not** bulk-download
  from `tile.openstreetmap.org`: the official
  [OSM tile policy](https://operations.osmfoundation.org/policies/tiles/)
  prohibits offline downloads from that community service.
2. Frame only the area needed in the QGIS map canvas. Tile counts quadruple at
  every added zoom level, so a small region and a practical range such as
  zoom 8 through 16 are preferable to exporting an entire country at zoom 19.
3. Open **Processing Toolbox → Raster tools → Generate XYZ tiles (Directory)**.
4. Use the map-canvas extent, choose minimum and maximum zooms within 3–19,
  select **PNG**, set tile width and height to **256**, leave **Use inverted
  tile Y axis (TMS conventions)** disabled, and select an output directory.
5. Confirm the output contains paths such as `12/2048/1362.png`. If obtaining
  an existing pack instead, extract it first and confirm it has the same XYZ
  directory layout and that its provider permits offline use and redistribution.

To upload the pack:

1. Connect the device and the browser to the same Wi-Fi network.
2. Open **Transfer** from the device's app drawer, visit the displayed URL, and
  enter the six-digit session code.
3. Choose **Offline OSM map (/tiles)**, select the generated output folder, and
  start the upload. The browser ignores unrelated files and uploads valid tiles
  sequentially while preserving their coordinates.
4. Existing tiles are skipped by default, allowing an interrupted upload to be
  resumed. Enable **Replace existing map tiles** when intentionally refreshing
  a pack.
5. Close Transfer after completion. In **Map options**, disable **Topographic
  map** and enable **Tiles from SD card**. Disable Wi-Fi to verify that the
  uploaded area renders offline.

Individual PNG tiles must be no larger than 256 KB. Keep the map provider's
required attribution and licence information with any pack you distribute.

## Build

[PlatformIO](https://platformio.org/) pulls the core fork and all libraries
automatically:

```bash
pio run -e heltec_v4_tft_companion_radio_usb_tcp_touch   # Heltec V4 TFT
pio run -e LilyGo_TDeck_companion_radio_touch            # LilyGo T-Deck
pio run -e crowpanel_35_companion_radio_touch             # CrowPanel Advance 3.5
pio run -e crowpanel_50_companion_radio_touch             # CrowPanel Advance 5.0
pio run -e crowpanel_70_companion_radio_touch             # CrowPanel Advance 7.0
# or just `pio run` to build the configured default environments
```

Flash with the NVS-preserving 4-component chain (bootloader / partitions /
boot_app0 / firmware at `0x0 / 0x8000 / 0xe000 / 0x10000`) so saved Wi-Fi
credentials survive, not a merged image, which 0xFF-pads and wipes NVS.

## Contributing

Contributions are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md). One topic per
PR; inbound contributions are accepted under the project's GPL-3.0 license.

## License

**GPL-3.0-or-later**: see [LICENSE](LICENSE). wadamesh is copyleft: anyone who
distributes a build or a fork must also make their source available under the GPL.
This keeps the UI open and concentrates community effort instead of fragmenting it
into closed forks.

wadamesh incorporates and depends on
[MeshCore](https://github.com/meshcore-dev/MeshCore) (MIT, © Scott Powell /
rippleradios.com) and other third-party components; see [NOTICE](NOTICE) for the
full list and their licenses. MeshCore-derived files keep their MIT notices; the
combined work is distributed under the GPL (MIT is GPL-compatible). The MeshCore
fork that wadamesh builds against stays **MIT** on purpose, so its Wi-Fi/BLE hooks
remain upstreamable to MeshCore.
