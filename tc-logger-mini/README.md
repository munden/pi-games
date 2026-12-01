# TC Logger Mini: 1-probe WiFi thermocouple logger

The smallest useful build: **one thermocouple, live temperature over WiFi, every sample saved to a microSD card.**
Three modules, about a dozen jumper wires, one firmware file.

```
 T-type probe ──► MAX31856 ──┐
                             ├─ SPI ─ ESP32-S3 ──► WiFi: web page, JSON, CSV download
 microSD module ─────────────┘                └──► microSD: append-only log.csv
 5 V USB supply ─────────────────────────────►┘
```

> **Status:** syntax-checked on a host compiler with stub headers, **not yet compiled against the real
> ESP32 toolchain or run on hardware** (the authoring sandbox couldn't download PlatformIO's toolchain).
> If `pio run` shows a library-API error, it'll be a one-line fix; send me the message.

## Parts (ballpark prices)

| Part | Notes | ~Cost |
|---|---|---|
| ESP32-S3-DevKitC-1 | Any N8/N16R8 variant or clone. Plug USB into the port labelled **UART**. | $10–15 |
| MAX31856 breakout | Adafruit #3263 (has screw terminals). Cheap clones are fine, but confirm the chip is a **MAX31856**, not a MAX31855/MAX6675 (different chip and library). | $10–18 |
| microSD SPI breakout | 3.3 V-native board (e.g. Adafruit #4682). Skip modules that only work from 5 V. | $4–8 |
| Industrial microSD, 8–32 GB, FAT32 | Rated −25/−40 to 85 °C. Consumer cards die in heat. | $10–20 |
| **T-type** thermocouple probe | **Ungrounded** junction, stainless sheath, PFA-insulated lead, bare leads. | $10–25 |
| 5 V USB-C supply | Keep the mains adapter *outside* the wet room; run the low-voltage cable in. | $0–10 |
| Box, cable gland, vent plug, jumper wire | See "Before it goes in a wet room" below. | $15–25 |

Total: about **$60–100**. Drop the SD module and card for a 2-module build; the firmware keeps serving live data and
shows **NO CARD** on the page.

## Wiring

All logic is 3.3 V. The two SPI devices share one bus and have separate chip-selects.

| Signal | ESP32-S3 pin | MAX31856 | microSD module |
|---|---|---|---|
| Power | 3V3 | VIN | VCC |
| Ground | GND | GND | GND |
| Clock | GPIO12 | SCK | CLK |
| MOSI | GPIO11 | SDI | DI / MOSI |
| MISO | GPIO13 | SDO | DO / MISO |
| Chip select | GPIO10 | CS | - |
| Chip select | GPIO14 | - | CS |

Leave DRDY and FLT on the MAX31856 unconnected. Pins are set in `include/config.h`.

**Probe:** to the MAX31856 screw terminal. For T-type (ANSI colours) blue = **+**, red = **−**. If the number *falls* when
you warm the probe in your fingers, the leads are swapped. Twist/route the probe wire away from the power wiring.

## Build and flash

```bash
cd tc-logger-mini
cp include/secrets.example.h include/secrets.h   # then edit: WiFi name and password
pio run -t upload
pio device monitor
```

You should see one line every 10 s, e.g. `TC 21.43 C (70.57 F)  CJ 23.10 C  fault 0x00 (none)  SD ok  WiFi ok`.
Open `http://tc-logger.local/` (or the IP it prints). If it can't join your WiFi within 15 s it starts its own network,
**TC-Logger** (password from `AP_PASS`), at `http://192.168.4.1/`, and keeps trying the real one in the background.

| URL | What |
|---|---|
| `/` | Live °F/°C, 5-minute trend, SD and WiFi status |
| `/json` | Latest reading (`tc_c`, `tc_f`, `cj_c`, `fault`, `sd`, `logged`, ...) |
| `/log.csv` | Whole SD log |

## Log format

```
epoch_utc,iso_utc,uptime_s,temp_c,cj_c,fault
1796083200,2026-12-01T00:00:00Z,86400,21.43,23.10,0x00
```

- One row per `SAMPLE_INTERVAL_S` (default 10 s). Each row is opened, appended and **closed** straight away, so pulling
  power loses at most the row in flight.
- A bad reading (open probe, etc.) logs a **blank** `temp_c` plus the fault code, never a fake number.
- Time is UTC from NTP. Before the first sync `epoch_utc` is `0` and `iso_utc` is empty; `uptime_s` is always there, so
  early rows can be re-timed from the first synced row.

## Bring-up checks (do these before trusting it)

1. **Ice bath** (crushed ice and water, stirred): should read 0 °C ± about 1 °C.
2. **Warm the tip** in your fingers: the reading should rise.
3. **Unplug the probe:** page shows *Fault: probe open/disconnected*, CSV `temp_c` goes blank.
4. **Pull the SD card:** page shows *NO CARD*, live data continues; reinsert and logging resumes within 30 s.
5. **Pull USB and re-plug:** `log.csv` still has every prior row.

## Troubleshooting

- **"MAX31856 not responding"** in the serial log: check CS/SDI/SDO/SCK, 3V3 and GND.
- **Temperatures are garbage only when the SD card is inserted:** some SD modules don't release MISO when deselected.
  Move the SD module to a second SPI bus (a second `SPIClass` on the S3's other SPI host), or swap the module.
- **Reads a few °C off:** the MAX31856's cold-junction sensor is on its own board. Keep that board away from the ESP32
  and anything warm, and out of airflow, so it sits at the same temperature as the screw terminals.
- Mains-noise filter defaults to 60 Hz; set `MAINS_FILTER` to `MAX31856_NOISE_FILTER_50HZ` outside North America.
- K-type probe? Set `TC_TYPE` to `MAX31856_TCTYPE_K`. T-type is about 3× tighter at 0–60 °C (IEC Class 1: ±0.5 °C vs ±1.5 °C).

## Before it goes in a wet room (100% RH, up to 140 °F)

This build has **no battery** and the hot, wet part should be as small as possible:

- Put the ESP32/MAX31856/SD in a **vented IP67 box**; cable glands point **down** with a drip loop so water can't wick in
  along the wire. Stainless hardware.
- **Conformal-coat** the boards after bring-up (keep the SD slot, USB port and screw-terminal clamps clear).
- Use an industrial SD card; inside the box it can reach well over 140 °F.
- Power from a 5 V supply located **outside** the wet zone. No mains inside the room.
- Don't run it from a USB power bank: many shut off when the load is below ~100 mA, and Li-ion packs shouldn't sit at 140 °F.
- The web page has no login: anyone on the same WiFi can read the data and download the log. Fine for a closed
  network, not for open WiFi.

## Where it grows

- **More probes:** add a MAX31856 + one CS pin each on the same SPI bus (use ungrounded junctions, or channels interact
  through wet compost).
- **Air pod:** SHT45 + SCD41 on I²C.
- **Battery (LiFePO4 + BMS), MQTT, store-and-forward:** the full platform design from the earlier discussion.
