# User guide

The window has a sidebar with ten pages. The connection status, the
endpoint and the uptime are always shown at the top.

- [Overview](#overview)
- [Connect](#connect)
- [Params](#params)
- [AT](#at)
- [Logs](#logs)
- [Delay](#delay)
- [DTC](#dtc)
- [Vehicle](#vehicle)
- [Faults](#faults)
- [Settings](#settings)
- [Command palette](#command-palette)
- [What is saved between launches](#what-is-saved-between-launches)

## Overview

The emulator at a glance: server state and address, request / response
counters, the main live values, one-tap scenarios and the latest traffic.
**Open logs** jumps to the full log.

## Connect

Choose how your application reaches the emulator, then slide the switch to
start the server.

| Type | What you set | Details |
|---|---|---|
| **Wi-Fi** | Listen address (`0.0.0.0` = all networks), port | The emulator is a TCP server like a Wi-Fi ELM327. The page lists this computer's addresses to type into your app. |
| **Bluetooth** | Serial port, baud rate | A Bluetooth serial port the OS created (`/dev/cu.*`, `COMx`). |
| **USB / COM** | Serial port, baud rate | A USB-serial adapter or a virtual port pair. |
| **BLE** | Device name, characteristic layout | This computer advertises as a Bluetooth LE OBD adapter. |

Settings are locked while the server runs; stop it to change them. Step-by-step
setup for each type, including an ESP32: [connections.md](connections.md).

## Params

Tiles for the main vehicle values. Drag a tile to change the value, or tap the
number to type it.

- **Scenario**: Idle, City, Highway, Overheat and Redline set several values
  at once.
- **Value mode** (Manual / Random / Drive) and **Smooth transitions** sit in the
  scenario panel. See [simulation.md](simulation.md#value-modes).
- **Live response** shows the exact reply a client would get for each PID
  right now, with your current header and space settings.

## AT

A reference of every AT command and OBD PID the emulator understands, with a
description and a sample reply. Click a command, or type your own, to send it
to the emulator and see the real answer. It goes through your delay settings.

## Logs

Every request (RX) and response (TX) in real time.

- **Search**, **Auto-scroll**, **Pause / Resume**, **Clear**, **Export** (to a
  text file).
- Swipe a row to the left to **pin** it or **copy** it.

## Delay

How fast the adapter answers.

- **AT command** delay, **PID request** delay and random **jitter** (± ms).
- Presets: **Default** (500 / 50 / 0 ms), **Instant** (0 / 0 / 0), **Slow**
  (1500 / 300 / ±100), **Chaotic** (800 / 400 / ±500).
- **Effective latency** shows what a client feels, and the last 30 PID replies.
- Hold **Reset** to go back to the defaults.

## DTC

Diagnostic trouble codes reported by the simulated ECU.

- **Stored · 03** codes turn the MIL on (`0101`) and are cleared by `04`.
- **Pending · 07** codes were seen once but not confirmed; they don't turn the
  MIL on. `04` clears both lists.
- Add a code (`P`, `C`, `B` or `U`, then 0–3 and three hex digits), add a random
  one, or remove one. Up to 255 codes per list.
- **Vehicle protocol** decides how `03` is formatted: CAN replies carry a code
  count, older protocols send rows of three codes.

## Vehicle

The vehicle profile and every Mode 01 value.

- **Load profile…** opens a JSON profile. The bundled ones and the format are in
  [profiles/README.md](../profiles/README.md). The last loaded profile comes
  back on the next start.
- Profile summary: adapter version, protocol, control modules, VIN.
- **Mode 01 data**: a slider for every PID the car supports. PIDs the car does
  not list answer `NO DATA`.
- **Ranges**: turn it on to set a custom minimum and maximum per PID. Random and
  Drive modes stay inside them. **Reset ranges** brings back the full OBD-II
  ranges.

## Faults

Breaks the adapter on purpose so you can test how your app copes: no response,
`UNABLE TO CONNECT`, `NO DATA`, bus errors, incomplete and malformed replies,
late replies and connection drops.

- The master switch starts **off** on every launch, even though the
  percentages are saved.
- Presets: **Stable**, **Flaky Bluetooth**, **Bad wiring**, **Slow ECU**,
  **Ignition off**.
- **Drop the connection now** closes the port at once and reopens it after the
  outage time.
- Counters show what was injected since the last reset.

Exact behaviour of each fault: [simulation.md](simulation.md#fault-simulation).

## Settings

- **Appearance**: light or dark theme and the accent colour.
- **Language**: System, English or Русский. The change applies after a
  restart; **Restart now** does it for you.
- **Startup**: start the server on launch with the last connection settings.
- **Saved between launches**: what the app remembers, and the settings file
  path.
- **Reset all settings**: delays, faults, value modes, ranges, connection,
  theme and language go back to defaults. The vehicle profile stays.
- **About**: version and a link to the source.

## Command palette

Press **Ctrl+F** (**⌘F** on macOS) to open it. Type to search
actions, pages, scenarios and delay profiles. It also understands quick
settings:

```text
speed 120
rpm 3000
temp 95
volt 12.4
load 40
thr 25
```

Use ↑↓ to choose and ↵ to run.

## What is saved between launches

| Group | What |
|---|---|
| Connection | Type, address, port, serial port, baud rate, BLE name and layout |
| Delays | AT, OBD, jitter |
| Faults | All percentages and times (the switch always starts off) |
| Values | Mode, transition time, custom ranges |
| Vehicle | The last loaded profile |
| Interface | Theme, accent, language, start on launch |

Settings live in the standard place for your OS (on macOS a plist in
`~/Library/Preferences`). The exact path is shown on the Settings page.
