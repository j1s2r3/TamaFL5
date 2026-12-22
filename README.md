# TamaFL5

**TamaFL5** is a Flipper Zero pocket pet that feeds on real radio signals around you: 2.4 GHz Wi-Fi, 5 GHz Wi-Fi, Bluetooth Low Energy (BLE) and GPS. It talks over UART to a **HoneyHoneyTeam Apex 5 V2** (ESP32-C5 running ESP32Marauder v1.21.1) plugged into the Flipper's GPIO header.

It only listens. The pet "eats" the access points and BLE devices that the Apex 5 reports passively, and goes on "GPS Walks" when the Apex 5's GPS has a satellite fix. It never transmits attacks.

## Features

- **Dual-band Wi-Fi hunts (12 s):** TamaFL5 actively steps the Apex 5 through **2.4 GHz channels 1–13**, then through the main **5 GHz channels 36, 40, 44, 48, 149, 153, 157 and 161**. It re-sends the channel every 200 ms, so it works whether Marauder's channel hopping is on or off. (Marauder v1.21.1 leaves hopping off by default, so without this the radio would stay on channel 1.)
- **BLE hunts (8.5 s):** runs Marauder's BLE scan and copes with headless Marauder builds, which print BLE devices glued together without newlines.
- **GPS Walks (4.5 s):** reads NMEA data (`gpsdata`) from the Apex 5's GPS and rewards a satellite fix or satellites in view.
- **Tamagotchi care:** hunger, happiness and health; poops to clean up; sickness and medicine; manual Sleep/Wake.
- **Auto-Bedtime (22:00–06:00):** the pet sleeps overnight by the Flipper's clock, with slower decay.
- **Auto-Hunt:** after 90 s idle on the home screen, the pet goes hunting by itself.
- **Branching evolutions:** Egg → Baby (10 XP) → Teen (60 XP) → Adult (200 XP) → Elder (500 XP). The Adult/Elder form depends on what the pet has eaten: **Stone Golem** (mostly Wi-Fi), **Wave Phantom** (mostly BLE) or **Apex Dragon** (balanced diet).
- **Offline catch-up:** when you reopen the app, the pet's state catches up using the Flipper's real-time clock (up to 48 h).
- **Deauth Watch:** a passive counter of deauthentication frames heard nearby.
- **5V Power toggle:** turn the Apex 5's GPIO power off from Settings to save battery while the pet stays on screen. Exiting the app also cuts 5V power.

## Requirements

| Item | Details |
| --- | --- |
| Flipper Zero | Momentum firmware `mntm-012` (API `87.1`) |
| Add-on board | HoneyHoneyTeam Apex 5 V2 (ESP32-C5), flashed with ESP32Marauder `v1.21.1` |
| Connection | UART on GPIO pins **13 (TX) / 14 (RX)** at **115200 baud**, powered from the Flipper's 5V GPIO pin |

## Controls

| Button | Action |
| --- | --- |
| **Left** | Dual-band Wi-Fi hunt (2.4 GHz + 5 GHz) — feed |
| **Right** | BLE hunt |
| **Up** | Stats (press again to change page) |
| **Down** | Sleep / Wake |
| **OK** | Care & Settings menu (BLE scan, rest, clean, medicine, GPS walk, deauth watch, Auto-Hunt, Auto-Bedtime, UART, stats, settings) |
| **Back** | Go back / exit the app |

## Build & Install

1. Install [`ufbt`](https://github.com/flipperdevices/flipperzero-ufbt) (the micro Flipper Build Tool) and point it at the Momentum `mntm-012` SDK:
   ```sh
   pip install ufbt
   ufbt update --channel=release --index-url=https://up.momentum-fw.dev/firmware/directory.json
   ```
2. Clone this repository and build:
   ```sh
   git clone https://github.com/j1s2r3/TamaFL5.git
   cd TamaFL5
   python3 make_icon.py      # recreates tamafi_10px.png (the 10x10 app icon)
   ufbt
   ```
   This produces `dist/tamafi.fap`.
3. Copy `dist/tamafi.fap` to `/ext/apps/GPIO/tamafi.fap` on the Flipper's SD card (with qFlipper, or `ufbt launch` while the Flipper is connected over USB).
4. On the Flipper, open **Apps → GPIO → TamaFi**.

Your pet's progress is saved in `/ext/apps_data/tamafi/save.bin`.

## Credits

Inspired by [CiferTech's TamaFi](https://github.com/cifertech/TamaFi), the Wi-Fi-aware pocket pet. The Apex 5 board and firmware come from [HoneyHoneyTeam's Apex 5 project](https://github.com/HoneyHoneyTeam/ESP32-Marauder-5G-Apex-5-Module---For-Flipper-Zero) and [ESP32Marauder](https://github.com/justcallmekoko/ESP32Marauder).

## License

[MIT](LICENSE)
