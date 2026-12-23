# TamaFL5 v1.1.4

**What's new in v1.1.4: top bar spacing fix**

- Fixed the top bar overlap seen in v1.1.3, where `H:100`, the `5VA` badge and the battery percentage could touch. Earlier versions let neighbouring texts share 1 pixel of width, assuming each character ended in a blank column, but characters like `0`, `A` and `%` fill that column.
- The top bar is now laid out from the right with a guaranteed gap of at least 3 pixels between every element: battery percentage, then the `!5V` / `5VA` badge, then `ZZZ` while asleep.
- If the middle text (`F:100 H:100`) does not fit with those gaps, it is first shown without colons (`F100 H100`). If it still does not fit, a long Adult name is shortened (`Ping`, `Seraph`, `Glitch`, `Volt`, `Strat`, `Orbi`), and as a last resort the stats are shown as `100/100`. `ZZZ` is only drawn when everything still fits beside it.
- Checked against the real Flipper `FontSecondary` character widths for every combination of title, stats, badge, battery value and sleep state: the smallest gap is 4 pixels.

**What's new in v1.1.3: Smart 5V Auto**

- **`5V Power` now has three settings:** `OFF`, `ON` and `Auto`. In the menu it cycles `OFF` -> `ON` -> `Auto` -> `OFF`, and the choice is saved straight away.
  - **`OFF`**: the 5V GPIO output stays off. Wi-Fi and BLE hunts are paused: Auto-Hunt does not run, and a manual Wi-Fi (**Left**) or BLE (**Right**) hunt shows *"5V is OFF! Set Auto/ON"*. **Demo Mode** still works, because its scans are simulated. **GPS Walk** still works, because the Apex 5's GPS runs on 3.3V.
  - **`ON`**: 5V stays on the whole time the app is open (the old behaviour).
  - **`Auto`** (Smart on-demand): 5V stays **off** while idle, while the pet sleeps, in menus and during GPS walks. When a Wi-Fi or BLE hunt starts (manual or Auto-Hunt), TamaFL5 switches 5V on, shows *"Waking Apex 5..."* for about 2.5 seconds while the ESP32-C5 boots (and drops its boot messages so they are not mistaken for scan results), then runs the normal scan. As soon as the scan finishes or is cancelled with **Back**, 5V is switched off again. **UART Test** also powers the Apex 5 on for the test and off again when you leave that screen. Demo Mode scans do not switch 5V on.
- **Top bar:** `Auto` shows a compact **`5VA`** badge just left of the battery percentage; `OFF` still shows `!5V`; `ON` shows no badge. The same spacing and short-name rules keep everything from overlapping.
- **Saves:** the setting reuses the existing `5V Power` byte, so the save layout is unchanged (236 bytes). Existing saves keep their `OFF` or `ON` choice; only brand-new pets start in `Auto`. Exiting the app leaves 5V off in `Auto` and `OFF`.

**What's new in v1.1.2:**

- **Backlight is now `Auto` by default.** Earlier versions kept the Flipper's backlight forced on for as long as TamaFL5 was open. Now the backlight follows your normal Flipper/Momentum backlight timeout and turns off by itself, and any button press lights it again, just like in other apps.
- New menu item **`Backlight: Auto / Always On`** (below `Sound`). Choose `Always On` if you want the old behaviour. The choice is saved with your pet.
- The 5% low-battery alert lights the backlight, so the warning is readable even if the screen has gone dim.
- Your existing pet carries over: the new setting uses a spare byte in the save file, so the save layout is unchanged (236 bytes).

**What's new in v1.1.1:**

- The **Flipper battery percentage** is now **always visible** at the far right of the top bar, even when 5V power is off or the pet is asleep.
- A compact **`!5V`** badge appears just left of the battery percentage whenever the Apex 5's 5V power is off. The `F:NN H:NN` readout slides left only when the badges need the room, so nothing overlaps. While 5V is off, the long Adult names `Pingsprite`, `C5-Seraph` and `Glitchling` are shortened in the top bar to `Ping`, `Seraph` and `Glitch` when needed to fit; `ZZZ` is shown only when it fits beside everything else.
- **`5V Power: OFF`** now reliably switches off the 5V GPIO output, even if another app or Momentum left it on.


**TamaFL5** is an original multi-radio pocket pet for the **Flipper Zero** paired with a **HoneyHoneyTeam Apex 5 V2** add-on board (an ESP32-C5 running ESP32Marauder `v1.21.1`). The pet lives on the radio signals around it: **2.4 GHz Wi-Fi**, **5 GHz Wi-Fi**, **Bluetooth Low Energy (BLE)** and **GPS**. It talks to the Apex 5 over UART and only listens: it "eats" the access points and BLE devices the Apex 5 reports passively, and goes on "GPS Walks" when satellites are in view. It never transmits attacks.

v1.0 is a ground-up overhaul: new name, new original pixel-art sprites, a six-stage lifecycle inspired by the care-and-branching structure of modern Tamagotchi games such as *Tamagotchi Paradise*, four radio "fields" (biomes), a built-in mini-game, and fairer survival rules.

**What's new in v1.1:**

- An authentic Tamagotchi-style care engine: poops that depend on life stage and meals, real sickness triggers, 1–2 dose Medicine, interconnected health, and 30-minute Care Mistake windows (see [Care, Sickness & Health](#care-sickness--health)).
- A live **Flipper battery percentage** on screen, plus a one-shot low-battery alert at 5% (see [Flipper Battery](#flipper-battery)).
- v1.0 saves are upgraded automatically; the save-file layout is unchanged, so an existing pet carries over.

## The Four Apex 5 Radio Fields

Each radio the Apex 5 hears belongs to one of four fields. The pet's **home backdrop** changes to the field that dominates its diet, and the dominant field shapes which Adult species it grows into.

| Field | Radio | Feeds the pet via |
| --- | --- | --- |
| **Pulse** | 2.4 GHz Wi-Fi | Dual-band Wi-Fi hunt (**Left**) |
| **Aether** | 5 GHz Wi-Fi | Dual-band Wi-Fi hunt (**Left**) |
| **Echo** | Bluetooth Low Energy | BLE hunt (**Right**) |
| **Orbit** | GPS satellites | GPS Walk (**OK → GPS Walk**) |

## Lifecycle

| Stage | Reached at | Notes |
| --- | --- | --- |
| **Egg** | Start of every life | Wiggles and cracks on screen. Auto-hatches after **45 seconds**, or press **OK** to warm it and hatch instantly. |
| **Baby** | Hatching | Cannot die; its health never drops below 1. |
| **Kid** | 20 XP | Growing up. |
| **Young** | 80 XP | Care Mistakes start counting from this stage. |
| **Adult** | 200 XP | Becomes one of **6 original species** (see below), which is recorded in the Field Guide. |
| **Elder** | 500 XP | Crowned veteran form. Unlocks **OK → Next Gen**. |

### Adult species

| Species | How it evolves |
| --- | --- |
| **Voltkit** | Diet dominated by the **Pulse** field (2.4 GHz Wi-Fi), with good care |
| **Strato** | Diet dominated by the **Aether** field (5 GHz Wi-Fi), with good care |
| **Pingsprite** | Diet dominated by the **Echo** field (BLE), with good care |
| **Orbi** | Diet dominated by the **Orbit** field (GPS), with good care |
| **C5-Seraph** | A balanced multi-radio diet (two or more fields, none above 55% of the weighted diet), with good care |
| **Glitchling** | 3 or more Care Mistakes, whatever the diet |

Because 5 GHz networks and GPS fixes are rarer than 2.4 GHz and BLE, each 5 GHz network counts 6× and each GPS walk 15× when working out the dominant field.

### Care Mistakes

From the **Young** stage onward, Care Mistakes are counted. Like a real Tamagotchi, the pet gives you a **30-minute window** to answer its call before a mistake is counted. A Care Mistake is counted when:

- hunger stays at 0 for more than 30 awake minutes;
- happiness stays at 0 for more than 30 awake minutes;
- 2 or more poops are left uncleaned for more than 30 awake minutes;
- sickness is left untreated for more than 30 awake minutes.

Each kind counts at most once per incident, and its latch only clears once the problem is fully fixed (for example, all poops cleaned). Care Mistakes are frozen while the pet sleeps, and 3 or more lead to the **Glitchling** Adult form.

### Field Guide and generations

- The **Field Guide** (**Up**, page 3) is a permanent collection log of the 6 Adult species, shown as `X/6`. Species you have not raised yet appear as `???`. Once unlocked, a species stays unlocked forever.
- **Next Gen** (**OK → Next Gen**, available once the pet is an Elder) starts a fresh Egg of the next generation. All current-life stats reset to 0, including 2.4 GHz, 5 GHz, BLE and GPS counts, while the Field Guide, generation number and Best Age carry over.
- If a pet passes away, press **OK** on the R.I.P. screen to start a new Egg.

## Features

- **Dual-band Wi-Fi hunts (12 s):** TamaFL5 actively steps the Apex 5 through **2.4 GHz channels 1–13**, then the main **5 GHz channels 36, 40, 44, 48, 149, 153, 157 and 161**, re-sending the channel every 200 ms. It works whether Marauder's channel hopping is on or off (Marauder v1.21.1 leaves hopping off by default, which would otherwise park the radio on channel 1).
- **BLE hunts (8.5 s):** runs Marauder's BLE scan and handles headless Marauder builds, which print BLE devices glued together without line breaks.
- **GPS Walks (4.5 s):** reads NMEA data (`gpsdata`) from the Apex 5's GPS and rewards satellites in view or a fix.
- **Signal Catch mini-game (15 s):** **OK → Play**. Move **Left**/**Right** to catch falling signal packets. Press **Back** to finish; a score above zero earns +15 to +25 happiness and +5 XP. Handy for cheering the pet up indoors.
- **Tamagotchi care:** hunger, happiness and health; stage- and meal-driven poops to clean; mild and severe sickness with 1–2 dose medicine; manual Sleep/Wake (details below).
- **Fair survival rules:**
  - Awake decay is scaled by stage: a needy Baby loses hunger fastest, while Adults and Elders are calmer (see the table below).
  - Asleep (tucked in with **Down**, or Auto-Bedtime): poops, sickness onset, sickness drain and Care Mistakes are frozen, hunger only drops slowly and never below 10 (so the pet cannot starve overnight), and health recovers (+1 every 20 minutes, if not sick and hunger is at least 20).
  - Offline catch-up: when you reopen the app, the pet catches up using the Flipper's real-time clock, up to 48 hours, using the same rules as live play.
- **Auto-Bedtime (22:00–06:00):** the pet sleeps overnight by the Flipper's clock.
- **Auto-Hunt:** when the app is open and the pet is awake and hungry (hunger below 70), it hunts by itself every 90 seconds, alternating Wi-Fi and BLE.
- **3-page Stats (Up):** **1/3 Vitals** (stage, species, hunger, happiness, health, Care Mistakes, age, generation), **2/3 Radio Diet** (2.4 GHz, 5 GHz, BLE, GPS counts and XP) and **3/3 Field Guide**. Use **Left**/**Right** to change page.
- **5V power control:** `5V Power` in the menu cycles `OFF` / `ON` / `Auto` (see v1.1.3 above). `Auto` powers the Apex 5 only while a Wi-Fi/BLE hunt or UART Test is running; `OFF` saves battery while the pet stays on screen. Since v1.1.1, switching it OFF cuts the 5V GPIO output even if another app or Momentum left it on. Exiting the app also cuts the 5V GPIO power automatically (if TamaFL5 switched it on).
- **Backlight:** `Auto` by default since v1.1.2, so the screen backlight times out normally to save battery; switch it to `Always On` from the menu if you prefer. Exiting the app always restores the normal backlight behaviour.
- **UART Test:** a diagnostics screen that sends raw Marauder commands (`info`, `sniffbeacon`, `sniffbt`, `gpsdata`, `stopscan`).

## Care, Sickness & Health

### Poops

Poops depend on **life stage** and **meals**, like a real Tamagotchi, and stop while the pet is asleep.

| Stage | Time-driven poop | Meal-driven poop |
| --- | --- | --- |
| **Baby** | every 25 awake minutes | after 2 successful feeding scans |
| **Kid / Young** | every 90 awake minutes | after 3 successful feeding scans |
| **Adult / Elder** | every 150 awake minutes | after 4 successful feeding scans |

Up to 3 poops can pile up in the room. Clean them with **OK → Clean Room**. A messy room also lowers happiness (an extra −1 every 20 awake minutes while any poop is on the floor).

### Decay by stage (awake)

| Stage | Hunger | Happiness |
| --- | --- | --- |
| **Baby** | −1 every 10 min | −1 every 12 min |
| **Kid / Young** | −1 every 18 min | −1 every 25 min |
| **Adult / Elder** | −1 every 24 min | −1 every 30 min |

### Sickness

The pet gets **mildly sick** when:

- **Dirty room:** 2 or more poops are left for 60 awake minutes, or 3 poops are left for 20 awake minutes. If 3 poops stay and the pet has been sick for more than 45 minutes, it becomes **severely sick**.
- **Neglect:** hunger stays at 0, or happiness stays at 0, for 45 awake minutes. After 90 minutes this becomes **severe**.
- **Overfeeding:** the pet is fed 3 times in a row while already at 100 hunger (*"Too full! Tummy ache!"*).

While sick, a skull blinks on screen and the top bar shows `[!] SICK` (mild) or `[!] SICK!` (severe). Happiness is capped at 50, and **OK → Play** is refused (*"Too sick to play!"*). Sickness only starts and gets worse while the pet is awake.

### Medicine

**OK → Medicine** refuses when the pet is healthy (*"Not sick!"*). Each dose lowers sickness by one level and restores **+15 health**: mild sickness needs **1 dose**, severe sickness needs **2 doses** (*"1 more dose needed!"*). When fully cured, the pet also gains **+10 happiness** (*"All better! +15 HP"*).

### Health

Health links all the other stats together (awake only):

| Situation | Health change |
| --- | --- |
| Hunger at 0 | −1 every 20 min |
| Happiness at 0 | −1 every 40 min |
| Mildly sick | −1 every 15 min |
| Severely sick | −1 every 10 min |
| Well cared for (not sick, no poops, hunger ≥ 60, happiness ≥ 60) | +1 every 30 min |
| Asleep (not sick, hunger ≥ 20) | +1 every 20 min |

A Baby's health never drops below 1.

## Flipper Battery

- The Flipper's battery percentage is shown live in the top-right of the home screen (`NN%`, or `NN%+` while charging) and as `Bat NN%` on **Stats page 1**. Since v1.1.1 the battery reading is always shown there; a compact `!5V` badge sits just left of it when the Apex 5's 5V power is off (`5VA` in `5V Power: Auto`), and `ZZZ` is shown beside it while the pet is asleep (when there is room).
- The battery is checked every 1.5 seconds.
- If the battery drops to **5%** while **not charging**, TamaFL5 plays a **one-shot beep, vibration and LED alert**, shows *"Battery 5%! Charge!"*, and **saves your pet immediately** so no progress is lost if the Flipper runs out. The alert re-arms once the Flipper is charging or the battery is back above 10%.

## Requirements

| Item | Details |
| --- | --- |
| Flipper Zero | Momentum firmware `mntm-012` (API `87.1`) |
| Add-on board | HoneyHoneyTeam Apex 5 V2 (ESP32-C5), flashed with ESP32Marauder `v1.21.1` |
| Connection | UART on GPIO pins **13 (TX) / 14 (RX)** at **115200 baud**, powered from the Flipper's 5V GPIO pin |

## Controls

### Home screen

| Button | Action |
| --- | --- |
| **Left** | Dual-band Wi-Fi hunt (2.4 GHz + 5 GHz) |
| **Right** | BLE hunt |
| **Up** | Open Stats |
| **Down** | Sleep / Wake (also wakes the pet during Auto-Bedtime) |
| **OK** | Open the menu; on an Egg, warm and hatch it; on the R.I.P. screen, start a new Egg |
| **Back** | Cancel a running scan, or exit the app (cuts 5V power) |

### Menu (OK)

| Item | What it does |
| --- | --- |
| Play: Signal Catch | Start the 15-second mini-game |
| GPS Walk | Check the sky for satellites |
| Clean Room (n) | Clean up poops |
| Medicine | Cure sickness |
| Next Gen | Start the next generation (Elder only) |
| Auto-Hunt | Toggle automatic hunting ON/OFF |
| Auto-Bed | Toggle Auto-Bedtime (22:00–06:00) ON/OFF |
| 5V Power | Cycle power to the Apex 5: `OFF` / `ON` / `Auto` (on-demand, only during Wi-Fi/BLE hunts and UART Test) |
| Sound | Toggle sound ON/OFF |
| Backlight | Toggle `Auto` (follows the Flipper backlight timeout, default) or `Always On` |
| Demo Mode | Toggle simulated scans (no Apex 5 needed) |
| UART | Switch between USART and LPUART |
| UART Test | Open the raw Marauder command screen |
| Reset Egg | Start a fresh Egg |

In the menu, **Up**/**Down** move, **OK** selects and **Back** returns.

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
   python3 make_icon.py      # recreates tamafl5_10px.png (the 10x10 app icon)
   ufbt
   ```
   This produces `dist/tamafl5.fap`.
3. Copy `dist/tamafl5.fap` to `/ext/apps/GPIO/tamafl5.fap` on the Flipper's SD card (with qFlipper, or `ufbt launch` while the Flipper is connected over USB).
4. On the Flipper, open **Apps → GPIO → TamaFL5**.

Your pet's progress is saved in `/ext/apps_data/tamafl5/save.bin`.

### Repository layout

| File | Purpose |
| --- | --- |
| `tamafl5.c` | App entry point, screens, input handling, UART and scanning |
| `tamafl5_logic.h` | Lifecycle, evolution, care engine, sickness, health, battery alert and save logic |
| `tamafl5_sprites.h` | Original pixel-art sprites |
| `application.fam` | Flipper app manifest |
| `make_icon.py` | Recreates the `tamafl5_10px.png` app icon |
| `tests/test_tamafl5.c` | Host unit tests for the game logic (run with `gcc -std=c11 -Wall -Wextra -Werror -o /tmp/t tests/test_tamafl5.c && /tmp/t`) |

## Credits & Inspiration

Inspired by [CiferTech's TamaFi](https://github.com/cifertech/TamaFi), the Wi-Fi-aware pocket pet, and by the lifecycle and care structure of modern Tamagotchi games such as *Tamagotchi Paradise*. TamaFL5 is its own project with original characters, names and artwork. The Apex 5 board and firmware come from [HoneyHoneyTeam's Apex 5 project](https://github.com/HoneyHoneyTeam/ESP32-Marauder-5G-Apex-5-Module---For-Flipper-Zero) and [ESP32Marauder](https://github.com/justcallmekoko/ESP32Marauder).

## License

[MIT](LICENSE)
