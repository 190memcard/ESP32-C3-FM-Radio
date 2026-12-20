# ESP32-C3 FM Radio

[Українська](README.md) · **English**

A portable digital FM receiver based on the ESP32-C3, RDA5807M and SSD1306 OLED, with physical buttons, automatic station scanning, RDS PS and INA226 battery monitoring. A mechanical switch interrupts the positive +5 V supply from the powerbank; in the OFF position, USB may be connected to the ESP32 for programming once external power sources are isolated.

<p align="center">
  <img src="docs/photos/prototype-oled.webp" width="330" alt="Working prototype: OLED shows PEREC FM, 105.5 MHz and battery voltage">
</p>
<p align="center"><em>Real photograph of the working prototype with INA226 status.</em></p>

**Version:** V1.0 UA. **Status:** DIY prototype. Verify compilation and sketch operation on your board before use.

[Features](#features) · [Hardware](#hardware) · [Wiring](#wiring) · [Firmware](#firmware) · [Controls](#controls) · [Photos](docs/PHOTOS.md)

## Features

- 87.5–108.0 MHz FM band, 100 kHz scan step.
- Automatic scanning for up to 60 stations; presets, selected station and volume stored in NVS (`Preferences`).
- RDS PS: station name (up to 8 printable ASCII characters) when valid; otherwise the display shows the Ukrainian label “Станція XX” (Station XX).
- Large, centered frequency; RadioText and RDS Clock Time deliberately disabled.
- 16 volume levels (0–15), hard mute at zero, temporary volume bar and 16×9 speaker icon.
- Mono, Bass Boost enabled, Soft Mute disabled; five buttons on one analog input.
- INA226 monitoring: battery voltage, current, approximate state of charge, charging indicator.
- Partial OLED refreshes, button debouncing, volume auto-repeat and deferred settings writes.
- Experimental Wi-Fi KeepAlive (disabled by default).

![Main screen and volume control illustration](docs/diagrams/display.svg)

## Hardware

| Component | Quantity | Role / specifications |
|---|---:|---|
| ESP32-C3 SuperMini, variant with onboard OLED | 1 | Controller; this project uses an external display |
| RDA5807M, RRD-102 Ver:2.0 | 1 | FM tuner, I²C, 3.3 V supply |
| SSD1306 128×64 I²C OLED | 1 | External screen at address 0x3C |
| FOXEER KEY23_V1_1 | 1 | Five-button resistive keypad |
| PAM8403 | 1 | Audio amplifier, 5 V supply |
| 5 Ω speaker | 1 | One output channel; select a suitable power rating |
| INA226 module with R100 | 1 | Voltage/current monitor; sensing the existing R005 requires a board-specific modification |
| SW6206 / V1284 | 1 | 1S powerbank board, charging and 5 V boost output |
| 21700 Li-ion 5000 mAh | 3 | 1S3P pack, nominal 15,000 mAh (not 3S) |
| 10 kΩ / 2.2 kΩ resistors | 2 / 1 | ADC pull-up and audio attenuator |
| FM antenna, DC switch, wiring, insulation and protection | as needed | Safe assembly |

<p align="center">
  <img src="docs/photos/esp32-c3-front.webp" width="190" alt="ESP32-C3 SuperMini">
  <img src="docs/photos/rda5807m-front.webp" width="190" alt="RRD-102 RDA5807M">
  <img src="docs/photos/foxeer-front.webp" width="190" alt="FOXEER keypad">
</p>
<p align="center"><em>ESP32-C3 · RDA5807M · FOXEER. More in the <a href="docs/PHOTOS.md">photo gallery</a>.</em></p>

## Wiring

> [!WARNING]
> Disconnect the battery and USB before soldering. Never feed 5 V into GPIO, SDA/SCL, RDA5807M or 3V3. Do not connect independent 5 V sources (computer and powerbank) to the ESP32 simultaneously without proper isolation. The SW6206 supports fast-charge negotiation: verify that the output supplying the radio stays at 5 V.

![Logical module wiring](docs/diagrams/wiring.svg)

### Shared I²C bus

| ESP32-C3 | SSD1306 | RDA5807M / RRD-102 | INA226 |
|---|---|---|---|
| GPIO0 | SDA | SDA / SDIO | SDA |
| GPIO1 | SCL | SCL / SCLK | SCL |
| 3V3 | VCC (3.3 V) | VCC (3.3 V) | VCC |
| GND | GND | GND | GND (common USB GND) |

- I²C runs at 100 kHz; the sketch temporarily uses 50 kHz for INA226, then restores 100 kHz.
- SDA/SCL pull-ups must go to 3.3 V. If modules already contain pull-ups, check the effective resistance rather than adding more unnecessarily. Without pull-ups, 4.7 kΩ on each line is a typical starting point.
- Expected addresses: OLED `0x3C`, RDA5807M `0x11` (presence check and random access), `0x10` (sequential read), INA226 `0x40`. Some RDA revisions also respond at `0x60`.
- RRD-102 pad numbering depends on the board orientation and revision. Verify **signal names and component side**, not just pad numbers, before soldering. See this [RRD-102 V2.0 pinout reference](https://briankhuu.com/blog/2015/01/02/reverse-engineering-rrd-102-v2.0-fm-radio-module-with-rds-decoding-capability/) (third-party trace analysis, not universal). ANT is for the antenna; use either LOUT or ROUT for audio.

### Buttons and audio

![Keypad pull-up and amplifier input attenuator](docs/diagrams/keypad-audio.svg)

- FOXEER: SIG/KEY to GPIO4, the other wire to GND; connect 10 kΩ between SIG and 3V3. Verify connector signals rather than relying solely on wire colors.
- Connect one RDA5807M audio output through 10 kΩ to the amplifier's L input; connect 2.2 kΩ from that node to GND. Use a PAM8403 module with an input coupling capacitor, or add a suitable capacitor according to the manufacturer's application circuit if absent.
- Connect the 5 Ω speaker **between L+ and L−**. Do not connect either speaker terminal to GND, combine speaker channels or connect the speaker directly to the tuner.
- Power the amplifier from a separate 5 V branch, not the ESP32 3V3 pin; use common signal ground.

### INA226 and power supply

![Power and measurement using the existing shunt](docs/diagrams/power-ina226.svg)

<p align="center">
  <img src="docs/photos/ina226-front-stock.webp" width="225" alt="INA226 before removing its R100 shunt">
  <img src="docs/photos/sw6206-front.webp" width="225" alt="SW6206 V1284 powerbank board with R005 shunt">
</p>
<p align="center"><em>INA226 before modification and V1284 powerbank PCB. These photos do not depict the final installation.</em></p>

**For the specific SW6206/V1284 prototype board:** the INA226 measures the voltage drop across the original R005 (0.005 Ω) shunt. The stock R100 (0.1 Ω) on the INA226 module has been removed; do not bridge its pads. Battery current does not pass through the INA226 module's power terminals.

| INA226 pin | Connection |
|---|---|
| VCC / GND | ESP32 3V3 / common USB GND |
| SDA / SCL | GPIO0 / GPIO1 |
| VBS | Pack B+ (battery voltage) |
| IN+, IN− | Separate ends of the existing R005; verify measurement polarity |
| ALE (ALERT) | Not connected |

- Do not bypass R005 by arbitrarily connecting B− to USB GND or modify the powerbank protection circuits. Keep its NTC temperature sensor in place.
- Check B+ voltage against the required ground with a multimeter before connecting. Here INA226 measures VBS relative to USB GND; with a low-side shunt this can differ slightly from B+–B−.
- In Serial logs, **positive current = discharge, negative current = charge**. During charging the OLED shows `+0.65A` (the magnitude) and `CHG`. Discharge is displayed without a sign.
- If INA226 is not installed or its reading is outside the accepted range, the OLED shows `INA226 --` and radio operation continues.
- Use a ready-made or professionally assembled protected 1S3P battery with matched conventional 4.2 V Li-ion cells, appropriate wiring, fuse, insulation and short-circuit/overcharge/over-discharge protection. Do not connect unverified cells or cells at different charge levels. This diagram is not a battery-pack fabrication guide.
- A DC-rated mechanical switch interrupts the **positive +5 V wire after the powerbank output and before the ESP32/PAM8403 supply branches**. GND remains connected. Choose a switch rated for the measured peak current. The switch disconnects the radio's external supply, not the charger.

#### Power switch and USB programming

| Position | ESP32 supply |
|---|---|
| ON | +5 V from the powerbank; computer USB disconnected |
| OFF | Powerbank +5 V is open; computer USB can power the ESP32 for programming |

Before connecting USB, move the switch to OFF and verify that external +5 V is disconnected and no other supply path powers the ESP32. If the PAM8403 shares the switched +5 V rail, disconnect its supply during programming to avoid overloading the computer USB port. After programming, unplug the computer USB cable before switching external power ON.

**Limitation:** SW6206 may turn off its output under a light load. Wi-Fi pulses are not a verified reliable fix. Reliable operation requires a tested power source that supports low-load operation. Do not bypass battery protection.

## Firmware

### Arduino IDE

1. Install [Arduino IDE](https://www.arduino.cc/en/software). In Boards Manager install **esp32 by Espressif Systems**. See the [official installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html).
2. In Library Manager install **U8g2** (Oliver Kraus) and **PU2CLR RDA5807** (Ricardo Lima Caratti). `Wire`, `WiFi` and `Preferences` come with the ESP32 Arduino core. No INA226 library is required.
3. Open [FM_Radio_V1_0.ino](firmware/FM_Radio_V1_0/FM_Radio_V1_0.ino) inside the matching sketch folder.
4. Select **ESP32C3 Dev Module** and the correct serial port. For a native-USB board use `USB CDC On Boot: Enabled`. Use Upload Speed 115200 for troubleshooting. Leave erase-all-flash disabled to preserve NVS.
5. Set the power switch to OFF, check that the ESP32 is isolated from external power and disconnect the amplifier supply if it shares the +5 V rail. Connect a data-capable USB cable to the computer and click Upload. After programming, unplug USB before turning external power ON.
6. Open Serial Monitor at **115200 baud**. Press RESET after programming if necessary.

If `Failed to connect to ESP32-C3: No serial data received` appears, hold BOOT, tap RESET, release BOOT, check the serial port again and retry the upload. See [esptool documentation](https://docs.espressif.com/projects/esptool/en/latest/esp32c3/advanced-topics/boot-mode-selection.html).

### Arduino CLI (alternative)

```sh
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32
arduino-cli lib install "U8g2" "PU2CLR RDA5807"
arduino-cli compile --fqbn esp32:esp32:esp32c3 firmware/FM_Radio_V1_0
```

A GitHub Actions compile workflow is included. It is not evidence of a successful build until it actually runs on GitHub.

### Sketch configuration

| Parameter | Default | Purpose |
|---|---|---|
| `SDA_PIN / SCL_PIN / KEY_PIN` | 0 / 1 / 4 | I²C and ADC pins |
| `FM_MIN / FM_MAX / FM_STEP` | 8750 / 10800 / 10 | Units of 10 kHz |
| `SCAN_RSSI` | 35 | Scan threshold |
| `MAX_STATIONS` | 60 | Maximum presets |
| `VOLUME_TIMEOUT` | 2000 ms | Volume overlay duration |
| `BAT_CAPACITY_AH` | 15.0 | 1S3P capacity |
| `SHUNT_OHM` | 0.005 | Existing R005 shunt |
| `WIFI_KEEP_ALIVE` | false | Experimental; can be manually enabled |
| `KA_ON_MS / KA_PERIOD_MS` | 3000 / 4000 | Wi-Fi pulse duration and period |

Wi-Fi KeepAlive uses a hidden local access point without internet access to increase power consumption. Change the example SSID/password in `startKeepAlive()` as needed before experimenting. It is not a web-control feature, a security measure or a guaranteed powerbank keep-alive solution.

## Controls

| Button | Action | Approximate ADC |
|---|---|---:|
| UP | Volume + (hold for auto-repeat) | 2618 |
| D / DOWN | Volume − | 7 |
| L / LEFT | Previous preset | 3206 |
| R / RIGHT | Next preset | 1755 |
| E / ENTER, short press | Mute / unmute | 3667 |
| E / ENTER, ≥3 s | Automatic scan | 3667 |
| E / ENTER during scan | Cancel after releasing the initial scan button | 3667 |
| Released | — | 4095 |

ADC values were measured on the prototype. Adjust the ranges in `readKey()` if needed. Scanning may take tens of seconds. Successful nonempty scans replace the preset list; cancelling or finding no stations preserves the existing list. Volume/preset changes are saved after 1.5 s; wait at least that long before turning the radio off.

## Battery measurements

INA226 is read directly over I²C using register 0x01 (signed shunt voltage) and 0x02 (bus voltage). Calculations:

- `V = rawBus × 0.00125 V`
- `I = int16(rawShunt) × 0.0000025 V / 0.005 Ω`
- `P = V × I`

SOC is a **rough voltage-based estimate**, not coulomb counting. Accuracy depends on load, temperature, cell aging and charging conditions. The display shows `CHG` when charging. INA226 sees the combined current through the stock shunt. SOC is recalculated from voltage after startup. This is not a battery management system.

## Troubleshooting

| Symptom | Check |
|---|---|
| Blank OLED | SDA/SCL, 3.3 V, GND, 0x3C address, SSD1306 128×64 model |
| RDA5807M not found | 0x11 address, common ground, supply and solder joints |
| Corrupted RDS characters | Antenna, signal quality, I²C; only printable ASCII and confirmed PS segments are accepted |
| Wrong or slow button response | 10 kΩ pull-up, ADC thresholds; disable experimental Wi-Fi |
| INA226 ERROR / invalid reading | 0x40 address, GND, VBS, 3.3 V and module solder joints |
| Current sign reversed | Confirm IN+/IN− polarity; disconnect power before changing wiring |
| Radio shuts off at low volume | Check the 5 V output during shutdown; SW6206 auto-off is possible |
| No serial data received | BOOT/RESET, USB data cable, serial port, 115200, power switch OFF |

## Repository and roadmap

```text
ESP32-C3-FM-Radio/
├── README.md
├── README.en.md
├── firmware/FM_Radio_V1_0/FM_Radio_V1_0.ino
├── docs/
│   ├── PHOTOS.md
│   ├── photos/
│   └── diagrams/
└── .github/workflows/compile.yml
```

Planned: test this public build on hardware, resolve SW6206 low-load shutdown reliably, calibrate SOC and develop an enclosure.

## References, credits and license

- [PU2CLR RDA5807](https://github.com/pu2clr/RDA5807) — tuner control library.
- [U8g2](https://github.com/olikraus/u8g2) — graphics library.
- [INA226 datasheet (Texas Instruments)](https://www.ti.com/lit/ds/symlink/ina226.pdf) — registers and conversion factors.
- [PAM8403 datasheet](https://www.mouser.com/datasheet/2/115/PAM8403-2998553.pdf) — amplifier application circuit.
- [Arduino ESP32: Tools Menu](https://docs.espressif.com/projects/arduino-esp32/en/latest/guides/tools_menu.html) — board settings.

Photographs are supplied by the prototype author; diagrams were created specifically for this repository. Third-party libraries are installed separately and retain their own licenses. The project owner has not yet selected a project license; public visibility does not automatically grant permission to reuse the code.
