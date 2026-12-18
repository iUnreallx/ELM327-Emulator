# Vehicle profiles

A profile makes the emulator answer like one specific car: the same protocol,
the same control modules, the same list of supported PIDs, VIN and fault codes.
PIDs the car does not support answer `NO DATA`, just like the real car, so
your client code meets the same gaps it will meet on the road.

Load a profile on the **Vehicle** page (*Load profile…*). The emulator
remembers it and loads it again on the next start; *Reset* returns to the
built-in profile (`default.json`).

## Bundled profiles

| File | Car | Protocol | Modules |
|---|---|---|---|
| `default.json` | Built-in profile | CAN 11/500 (6) | ECM |
| `nissan-note-e12-hr12ddr-mt.json` | Nissan Note E12 1.2 DIG-S (HR12DDR, supercharged), 5MT | CAN 11/500 (6) | ECM `7E8` |
| `nissan-note-e12-hr12ddr-cvt.json` | Nissan Note E12 1.2 DIG-S (HR12DDR), CVT | CAN 11/500 (6) | ECM `7E8`, CVT `7E9` |
| `nissan-note-e12-hr12de-mt.json` | Nissan Note E12 1.2 (HR12DE, no supercharger), 5MT | CAN 11/500 (6) | ECM `7E8` |
| `hyundai-solaris-1.6-at.json` | Hyundai Solaris / Kia Rio 1.6 (G4FC), 4AT | CAN 11/500 (6) | ECM `7E8`, TCM `7E9` |
| `lada-vesta-1.6.json` | Lada Vesta 1.6 16V (VAZ-21129) | CAN 11/500 (6) | ECM `7E8` |
| `lada-granta-kwp.json` | Lada Granta 1.6 8V (VAZ-11186) | ISO 14230-4 KWP fast (5) | ECM, address `10` |
| `example-*.json` | Examples for this guide | CAN 11/500 (6) | ECM, TCM |

The car profiles are **estimates**: protocol, engine, gearbox and start
values come from public specs, and the PID list is the set these engine
units usually report. Nobody has published real `0100` answers for these
cars, so the masks of your car may differ by a few PIDs. Every file says so
in `notes`. The emulator ignores `notes` and any other key it does not know.
For an exact copy of your car, record it as shown below and compare.

The VINs are made up (`EMU` after the manufacturer code), so a VIN decoder
still recognises the make (`SJN` Nissan UK, `Z94` Hyundai Russia,
`XTA` AvtoVAZ).

## Recording a profile from your car

You need the car once, for about ten minutes. You send ~20 commands to the
real adapter, save the answers, and turn them into a JSON profile. After that
you develop against the emulator and only go back to the car for final checks.

### Step 1. Pick a terminal for your adapter

| Adapter | Terminal |
|---|---|
| Classic Bluetooth (most cheap ELM327 clones) | **Android:** *Serial Bluetooth Terminal* (Kai Morich). Pair the adapter in Android settings first (PIN is usually `1234` or `0000`), then in the app: *Devices → Bluetooth Classic*. iPhone cannot talk to classic Bluetooth adapters. |
| Bluetooth LE | **Android:** the same app, *Devices → Bluetooth LE*. **iPhone:** *BLE Terminal*, *LightBlue* or similar: write commands to characteristic `FFF2` (or `FFE1`), read notifications from `FFF1` (or `FFE1`). |
| Wi-Fi | Join the adapter's Wi-Fi network, then `nc 192.168.0.10 35000` (macOS / Linux) or PuTTY *Raw* to the same address (Windows). On a phone: any TCP terminal app. |
| USB | **macOS / Linux:** `screen /dev/cu.usbserial-XXXX 38400` (the name differs per cable, see `ls /dev/cu.*`). **Windows:** PuTTY, serial, 38400 baud. |
| Your own firmware | Send the commands below from code and print every answer up to `>`. |

### Step 2. Prepare

1. **Line ending is CR.** In Serial Bluetooth Terminal: *Settings → Send → Newline: CR*. Without it the adapter never answers.
2. **Ignition on, engine running if you can.** With the ignition off most modules stay silent and you get `UNABLE TO CONNECT`.
3. **Never send `04`.** It clears the fault codes in the car. Nothing in the list below writes to the car.
4. Send one command at a time and wait for the `>` prompt before the next one.

### Step 3. Send the commands

| # | Command | Why |
|---|---|---|
| 1 | `ATZ` | Reset. The reply is the version string → `elmVersion`. |
| 2 | `ATE0` | Echo off, the log is easier to read. |
| 3 | `ATI` | Version again (some clones answer differently to `ATZ`). |
| 4 | `ATRV` | Battery voltage → `voltage`. |
| 5 | `ATSP0` | Automatic protocol search. |
| 6 | `0100` | First request: the adapter searches the bus (`SEARCHING...` is normal). |
| 7 | `ATDPN` | Protocol number, e.g. `A6` → `"protocol": 6`. |
| 8 | `ATDP` | Protocol name, for your own notes. |
| 9 | `ATH1` | Show headers: from now on every line starts with the module that sent it. |
| 10 | `0100` | Supported PIDs 01–20 of every module → `masks["00"]`. |
| 11 | `0120` | PIDs 21–40 → `masks["20"]`. Stop at the first `NO DATA`. |
| 12 | `0140` | PIDs 41–60 → `masks["40"]`. |
| 13 | `0160`, `0180`, `01A0`, `01C0` | The rest, while the car keeps answering. |
| 14 | `0900` | Which mode 09 data the car has. |
| 15 | `0902` | VIN → `vin` (several lines). `NO DATA` means the car does not report it. |
| 16 | `0904` | Calibration ID → `calibrationId` (optional). |
| 17 | `090A` | Module names → `ecus[].name` (optional, many cars answer `NO DATA`). |
| 18 | `03` | Stored fault codes → `dtcs`. |
| 19 | `07` | Pending fault codes → `pendingDtcs` (optional). |
| 20 | `ATH0` | Headers off again. |

Optional, at idle, for realistic start values (`values`): `010C` (rpm),
`0105` (coolant), `010B` (MAP), `010F` (intake air), `0110` (MAF),
`012F` (fuel level).

### Step 4. Save the log

In Serial Bluetooth Terminal: *⋮ → Save* (or select all and share). Keep the
whole log, including the lines you do not understand. The VIN identifies
your car: replace it with a made-up one if you share the log.

### Step 5. Turn the log into a profile

Let the script do it (Python 3, nothing to install):

```bash
python3 tools/log2profile.py car-log.txt -o profiles/my-car.json --name "My car"
```

It prints what it found and warns about anything it could not reproduce:

```
protocol 6; modules: 7E8 (3 masks), 7E9 (2 masks); VIN: 1HGBH41JXMN109186; codes: 1
```

- `--hide-vin` puts a sample VIN in the profile instead of yours.
- The log may have timestamps, echo (`ATE1`), spaces off (`ATS0`) and
  headers on or off; lines that are not part of the conversation are skipped.
- If the log has no `ATH1` and the car has several modules, the script can
  still split `0100`… between them, but answers to `03`, `07` and `09` all go to
  the first module (it warns about this). Record with `ATH1` to avoid it.
- Answers to single PIDs (`010C`…) become start `values`; PIDs the
  emulator has no formula for are kept as exact bytes in `raw`.

The rest of this step shows what the script does, so you can check its
result or build a profile by hand.

A shortened log of a car with an engine module (`7E8`) and a gearbox
module (`7E9`):

```
>ATZ
ELM327 v1.5
>ATRV
14.1V
>ATDPN
A6
>ATH1
OK
>0100
7E8 06 41 00 BE 3F A8 13
7E9 06 41 00 98 18 00 01
>0120
7E8 06 41 20 90 05 80 01
7E9 06 41 20 00 00 00 00
>0140
7E8 06 41 40 40 80 00 00
>0160
NO DATA
>0902
7E8 10 14 49 02 01 31 48 47
7E8 21 42 48 34 31 4A 58 4D
7E8 22 4E 31 30 39 31 38 36
>03
7E8 04 43 01 01 71
7E9 02 43 00
```

Field by field:

1. **`elmVersion`** — the reply to `ATZ`: `"ELM327 v1.5"`.
2. **`voltage`** — the reply to `ATRV` without `V`: `14.1`.
3. **`protocol`** — the digit after `A` in `ATDPN`: `6`.
4. **`ecus`** — one entry per distinct header in the `0100` reply: `7E8` and `7E9`.
5. **`masks`** — in every line `<header> 06 41 <pid> <4 bytes>`, the 4 bytes
   are the mask: `7E8` gets `"00": "BE3FA813"`, `"20": "90058001"`,
   `"40": "40800000"`; `7E9` gets `"00": "98180001"`, `"20": "00000000"`.
6. **`vin`** — take the `0902` lines of one module, drop the header (`7E8`),
   the frame byte(s) (`10 14` in the first line, `21`, `22`… in the next),
   and `49 02 01`. What is left is the VIN in ASCII:
   `31 48 47 42 48 34 31 4A 58 4D 4E 31 30 39 31 38 36` → `1HGBH41JXMN109186`.
   Without headers the same reply looks like `014`, `0: 49 02 01 31 48 47`,
   `1: …`: drop the `N:` prefixes and `49 02 01`.
7. **`dtcs`** — in `43 01 01 71`, `43` is the reply to `03`, `01` is the number
   of codes, then every code is 2 bytes. The first hex digit gives the
   prefix, the other three are copied: `01 71` → `P0` + `171` → `P0171`.

   | First digit | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | A | B | C | D | E | F |
   |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
   | Prefix | P0 | P1 | P2 | P3 | C0 | C1 | C2 | C3 | B0 | B1 | B2 | B3 | U0 | U1 | U2 | U3 |

   The module that reported the codes gets `"dtcs": true` (the first one by
   default); `7E9 02 43 00` means the gearbox has none.

The result (this file is `example-from-car-log.json`):

```json
{
    "name": "Example: built from a car log",
    "protocol": 6,
    "elmVersion": "ELM327 v1.5",
    "voltage": 14.1,
    "vin": "1HGBH41JXMN109186",
    "dtcs": ["P0171"],
    "ecus": [
        {
            "name": "ECM-EngineControl",
            "header": "7E8",
            "masks": {"00": "BE3FA813", "20": "90058001", "40": "40800000"}
        },
        {
            "name": "TCM-TransmissionCtrl",
            "header": "7E9",
            "masks": {"00": "98180001", "20": "00000000"}
        }
    ]
}
```

If you are not sure about a step, keep the log: it is the source of truth,
and a profile can always be rebuilt from it.

### Step 6. Check the profile in the emulator

1. Open the **Vehicle** page, *Load profile…*, pick your JSON. A mistake in
   the file is shown in red with the field name.
2. Connect a terminal to the emulator the same way your app will (USB to
   the ESP32, or a virtual pair on macOS:
   `socat -d -d pty,raw,echo=0,link=/tmp/elm-emu pty,raw,echo=0,link=/tmp/elm-client`,
   emulator on `/tmp/elm-emu`, `screen /tmp/elm-client 38400`). Over Wi-Fi:
   start the emulator in Wi-Fi mode and run `nc 127.0.0.1 35000`. All the
   options are in [docs/connections.md](../docs/connections.md).
3. Send the same commands from Step 3. The replies to `ATDPN`, `0100`,
   `0120`…, `0902` and `03` must match the car byte for byte. Live values
   (`010C`…) differ, that is expected: set them with the sliders.

### When something goes wrong

| Reply in the car | Meaning | What to do |
|---|---|---|
| nothing, no `>` | Wrong line ending or baud rate. | Set CR; for USB try 38400, then 9600 and 115200. |
| `?` | The adapter did not understand the command. | Check for typos; letters `O` and digit `0` are different. |
| `UNABLE TO CONNECT`, `BUS INIT: ...ERROR` | The adapter found no ECU. | Ignition on, engine running; check the adapter sits firmly in the port. |
| `CAN ERROR` | Wrong CAN speed or a bus problem. | Send `ATSP0` again, then `0100`. |
| `NO DATA` on `0902` / `090A` | The car does not report it. | Leave `vin` empty / skip `name`. |
| `STOPPED` | A command was sent before `>`. | Wait for `>` and repeat. |

## Format

```json
{
    "name": "My car",
    "protocol": 6,
    "elmVersion": "ELM327 v1.5",
    "voltage": 14.1,
    "vin": "1HGBH41JXMN109186",
    "calibrationId": "CAL-0001",
    "dtcs": ["P0171"],
    "pendingDtcs": ["P0420"],
    "ecus": [
        {
            "name": "ECM-EngineControl",
            "header": "7E8",
            "masks": {"00": "BE3FA813", "20": "90058001"}
        },
        {
            "name": "TCM-TransmissionCtrl",
            "header": "7E9",
            "pids": ["01", "speed"],
            "mode09": false,
            "dtcs": false
        }
    ],
    "values": {"rpm": 800, "coolant": 90},
    "raw": {"03": "0200"}
}
```

| Field | Required | Meaning |
|---|---|---|
| `name` | no | Shown on the Vehicle page. |
| `protocol` | no, `6` | Protocol number as in `ATDPN`: 1 J1850 PWM, 2 J1850 VPW, 3 ISO 9141-2, 4 KWP 5-baud, 5 KWP fast, 6 CAN 11/500, 7 CAN 29/500, 8 CAN 11/250, 9 CAN 29/250. Changes the reply format (headers, multi-frame, mode 03 layout). |
| `elmVersion` | no | Reply to `ATZ` / `ATI`. |
| `voltage` | no, `13.7` | Reply to `ATRV` and PID `42`. |
| `vin` | no | Up to 17 characters. Empty → `0902` answers `NO DATA`. |
| `calibrationId` | no | Up to 16 characters, reply to `0904`. |
| `dtcs` | no | Stored codes for mode `03`, e.g. `"P0133"`. They turn the MIL on in `0101`. |
| `pendingDtcs` | no | Pending codes for mode `07`. They do not turn the MIL on. `04` clears both lists. |
| `ecus` | **yes** | Control modules, at least one. |
| `ecus[].name` | no | Up to 20 characters, reply to `090A`. |
| `ecus[].header` | no, `7E8`, `7E9`… | 11-bit CAN id shown with `ATH1`. |
| `ecus[].address` | no, `10`, `18`… | Hex byte: source address for 29-bit CAN (`18 DA F1 xx`) and protocols 1–5. |
| `ecus[].pids` | one of these | Supported mode 01 PIDs: hex (`"0C"`) or name (`"rpm"`, see below). |
| `ecus[].masks` | one of these | Raw answers to `0100`, `0120`… copied from the car. |
| `ecus[].mode09` | no | Answers mode 09 (VIN…). Default: first module only. |
| `ecus[].dtcs` | no | Holds the `dtcs` and `pendingDtcs` codes. Default: first module only; others answer with zero codes. |
| `values` | no | Start values, by PID hex or name, in real units (rpm, °C, %…). |
| `raw` | no | Fixed reply bytes for PIDs without a formula, e.g. `"03": "0200"`. |

A PID the car lists but the emulator has no formula for answers zeros of the
right length (PIDs 01–60), unless you give its bytes in `raw`.

### PIDs with formulas

These can be changed live on the Vehicle page:

| PID | Name | Unit | | PID | Name | Unit |
|---|---|---|---|---|---|---|
| `04` | `load` | % | | `1C` | `obdStandard` | |
| `05` | `coolant` | °C | | `1F` | `runTime` | s |
| `06` | `stft` | % | | `21` | `distanceMil` | km |
| `07` | `ltft` | % | | `2F` | `fuelLevel` | % |
| `0A` | `fuelPressure` | kPa | | `31` | `distanceCleared` | km |
| `0B` | `map` | kPa | | `33` | `baro` | kPa |
| `0C` | `rpm` | rpm | | `42` | `voltage` | V |
| `0D` | `speed` | km/h | | `46` | `ambientTemp` | °C |
| `0E` | `timing` | ° | | `51` | `fuelType` | |
| `0F` | `intakeTemp` | °C | | `5C` | `oilTemp` | °C |
| `10` | `maf` | g/s | | `5E` | `fuelRate` | L/h |
| `11` | `throttle` | % | | | | |

PID `01` (monitor status) is computed from the stored codes: the MIL bit is
set while any code is stored.

## Adapter behaviour worth knowing

- Commands run when `\r` arrives, so a command split across several writes
  works. An empty line repeats the last command.
- After `ATZ` / `ATSP0` the first OBD request prints `SEARCHING...` before
  the answer, as a real adapter does.
- A manual protocol that does not match the car (`ATSP3` on a CAN car)
  answers `BUS INIT: ...ERROR` / `CAN ERROR`.
- A trailing response count (`010C1`) is accepted.
- On CAN, up to six PIDs per request are answered (`010C0D`).

Full command reference: [docs/protocol.md](../docs/protocol.md). To test
how your client copes with a bad adapter or a car with the ignition off, see
the fault simulation in [docs/simulation.md](../docs/simulation.md#fault-simulation).
