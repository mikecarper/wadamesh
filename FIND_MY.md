# Find My beacon while powered off

On the **T-LoRa Pager** (SX1262 and LR1121) and **T-Deck / T-Deck Plus**,
**Power off + beacon** sleeps the ESP32 and wakes it roughly once a minute for a
short Bluetooth broadcast. The first burst starts a few seconds after power-off.
The display, GPS, and mesh radio stay off. Ordinary **Power off** does not send
a beacon. The T-Deck's power switch must remain on for beaconing to work.

On the Pager, enable **Settings → Bluetooth → Find My beacon → Beacon only
after motion** to skip stationary broadcasts. The motion sensor stays powered
and records qualifying movement while the ESP32 is in deep sleep. The ESP32
checks once a minute and only starts Bluetooth when it finds a motion event.
This requires **Power off + beacon**. Battery ship mode cuts the sensor's power.

To resume normal operation, press **BOOT** on the Pager, or click the T-Deck's
trackball (use reset if trackball wake is disabled). The Pager's power key
controls its charger; it is not the wake input in this mode.

The Heltec V4 and V4-R8 do not offer the option because their current firmware
slots do not have room for the feature.

Install a WadaMesh build made from a checkout containing these changes before
following the setup below. A previously published firmware release will not
gain the option until it is updated. Choose the firmware for the Pager's actual
radio variant; the device list is in [DEVICES.md](DEVICES.md).

## Apple Find My app: experimental setup

The firmware can use rotating keys intended for an item in **Apple's Find My
app**. Registration uses the unofficial
[ESP32 Find My](https://github.com/VibeCoderLab/esp32-findmy-integration)
research project: it creates encrypted tracker records in the owner's Apple
account using private Apple interfaces. It is not Apple's normal accessory
pairing process or an MFi-certified accessory. Its author reports a location
shown in Find My on one account; other accounts, ESP32-S3 hardware and future
Apple changes have not been validated. This repository's integration has not
yet been tested against a live Apple account or physical radio.

This setup can show a location in Find My when it works. It does not implement
nearby finding, Precision Finding, or sound playback. The research registration
uses an AirTag product profile and may cause Apple's app to label the item as an
AirTag; that label does not mean the radio contains AirTag hardware. Reports
depend on nearby participating Apple devices hearing a burst and connecting to
the network. A one-minute beacon interval does not guarantee one-minute updates.

### Register and import

Registration requires Linux or WSL, an Apple account with two-factor
authentication, a recoverable iCloud Keychain device and its screen-unlock
passcode, and an existing BeaconStore zone. Follow the registration project's
[prerequisites and limitations](https://github.com/VibeCoderLab/esp32-findmy-integration/blob/1c0ede3989ee11bd97e9bed169a7fbc6a99db460/README.md).
That project stores sensitive account sessions and tracker keys locally; keep
its private directory secure. Enter passwords and passcodes only into the local
tools, never into the radio or a message.

1. In Linux/WSL, obtain the pinned project version and set up its dependencies:

   ```sh
   git clone https://github.com/VibeCoderLab/esp32-findmy-integration.git ~/esp32-findmy-registration
   cd ~/esp32-findmy-registration
   git checkout --detach 1c0ede3989ee11bd97e9bed169a7fbc6a99db460
   ./scripts/setup.sh
   ```

   Do **not** run its `install.sh`: that script flashes its separate firmware,
   which would replace WadaMesh. The registration project's setup requires
   `git`, `curl`, `7z`, and `uv` and uses Python 3.12 in its own environment.
   If the pinned project and its dependencies have already been prepared,
   change into that checkout and continue with the next step.
2. Prepare and register your own tracker. `prepare` reads the account's
   recoverable keychain material; `apply` creates two records in that Apple
   account. The project prevents automatic recovery retries and provides a
   `remove` command for the records it created.

   ```sh
   ./scripts/login.sh
   ./scripts/register.sh prepare --name 'T-Pager' --emoji '📍'
   ./scripts/register.sh apply
   ./scripts/register.sh status
   ```

   Continue only when the journal reports `created_verified`. Keep the project
   and its private registration data so the same tracker can be maintained or
   removed. Follow its instructions if login, recovery or registration fails.
3. With the SD card mounted on the computer, export the device file. Replace
   `/path/to/wadamesh-tak` with this checkout and `/path/to/sd` with the card's
   root directory. From WSL, a Windows drive such as `E:` is usually `/mnt/e`.

   ```sh
   .venv/bin/python /path/to/wadamesh-tak/scripts/findmy_native_export.py \
     private/tracker.private.json /path/to/sd/findmy.wdb
   ./scripts/logout.sh
   ```

   The export refuses to overwrite a file and verifies the registration
   journal. It writes a public point and rolling secret, not the master private
   key used to decrypt locations. The rolling secret is still sensitive: remove
   or securely store the SD-card copy after importing it.
4. Insert the card into the radio. Open **Settings → Bluetooth → Find My
   beacon**, then select **Import Find My from SD**. The status should read
   **Find My app**. Synchronize the radio's clock using GPS, Wi-Fi or a
   companion. The Find My key changes every 15 minutes, so beacon mode requires
   a current clock; it refuses to start when the clock is not trusted or has
   moved behind the saved key period. The Pager reads its battery-backed clock
   during beacon wakes; if that clock repeatedly fails, the radio returns to
   normal boot. The T-Deck relies on the ESP32 clock while asleep, which can
   drift; wake it and resynchronize periodically during long periods of use.
   If a clock correction moves behind the saved key period, create and import
   a fresh device file from the same registered tracker.
5. Select **Power off + beacon**. In the Find My app, look for the registered
   item. The research project observed a wait of roughly 30 minutes for the
   first location; a report may take longer or never arrive if no participating
   device hears the short burst. Press BOOT on the Pager to return to WadaMesh.

To stop beaconing, choose ordinary **Power off** or remove the tracker in
Bluetooth settings. Removing it from the radio does not remove its Apple account
records; use the registration project's `register.sh remove` workflow for that.
A factory reset removes the radio's copy.

## OpenHaystack alternative

For an unofficial static-key beacon viewed using
[OpenHaystack](https://github.com/seemoo-lab/openhaystack) or
[Macless-Haystack](https://github.com/dchristl/macless-haystack), generate an
advertisement key and enter it in the same Bluetooth settings page. This option
does not create an item in Apple's Find My app. For Windows or Linux, generate a
Macless-Haystack import file and matching public key with:

```sh
python -m pip install cryptography
python scripts/findmy_keygen.py ~/wadamesh-pager-private.json --name "T-Pager"
```

Import the JSON into Macless-Haystack and enter the printed public key on the
radio. The JSON contains the private key and needs a secure backup. The command
refuses to overwrite an existing file. Unlike the Find My app mode, this static
key can be recognized in repeated broadcasts by nearby observers.

## Battery and verification

The Pager checks its BQ27220 fuel gauge on timer wakes; three consecutive
readings at or below 3% stop the timer and leave the unit asleep until BOOT or
reset. The T-Deck uses three voltage readings at or below 3.4 V. If the reading
is unavailable, the cutoff cannot be enforced. Battery life and reception have
not been measured on hardware.

The host tests exercise the actual rotation and sleep code with mbedTLS and
fake ESP32 peripherals. With mbedTLS 2.x development headers and library installed:

```sh
g++ -std=c++17 -DESP32_PLATFORM -DHAS_TOUCH_UI -DTLORA_PAGER -DPIN_USER_BTN=0 \
  test/test_findmy_native.cpp src/helpers/esp32/FindMyNative.cpp -lmbedcrypto \
  -o /tmp/test-findmy-native && /tmp/test-findmy-native
g++ -std=c++17 -I test/findmy_fakes -DESP32_PLATFORM -DHAS_TOUCH_UI \
  -DTLORA_PAGER -DPIN_USER_BTN=0 -DP_LORA_NSS=36 -DPIN_TFT_LEDA_CTL=42 \
  test/test_findmy_beacon.cpp src/helpers/esp32/FindMyNative.cpp -lmbedcrypto \
  -o /tmp/test-findmy-beacon && /tmp/test-findmy-beacon
python test/test_findmy_native_export.py
python test/test_findmy_keygen.py
```

For hardware validation, compare received BLE packets with the registered
tracker's current and next keys, check rotation across 15-minute boundaries and
after restarting or correcting the clock, and confirm a location in the native
app. Measure sleep current, button wake and low-battery behavior separately.
