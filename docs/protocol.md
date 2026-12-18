# Protocol reference

What the emulator understands and how it answers. The **AT** page in the app
lets you try every command live.

- [Requests and replies](#requests-and-replies)
- [AT commands](#at-commands)
- [OBD-II modes](#obd-ii-modes)
- [Mode 01 PIDs](#mode-01-pids)
- [Protocols](#protocols)
- [Error replies](#error-replies)

## Requests and replies

- A request ends with `\r`. Input is buffered until then, so a command may
  arrive in several pieces, and several commands may arrive in one write.
- Case and spaces don't matter: `01 0c`, `010C` and `010c` are the same.
- An empty line (just `\r`) repeats the last command.
- A reply ends with the `>` prompt. Lines are separated by `\r`
  (`\r\n` after `ATL1`).
- After `ATZ` / `ATD`: echo off, spaces on, linefeeds off, headers off,
  protocol auto. (A real ELM327 starts with echo on; most clients send
  `ATE0` anyway.)

## AT commands

### With an effect

| Command | Reply | Effect |
|---|---|---|
| `ATZ`, `ATWS` | `ELM327 v1.5` (or the profile's `elmVersion`) | Reset settings |
| `ATD` | `OK` | Reset settings |
| `ATI` | `ELM327 v1.5` | Version |
| `AT@1` | `OBDII to RS232 Interpreter` | Device description |
| `ATRV` | `13.7V` | Battery voltage (the **voltage** value) |
| `ATIGN` | `ON` | Ignition input |
| `ATE0` / `ATE1` | `OK` | Echo off / on |
| `ATS0` / `ATS1` | `OK` | Spaces in replies off / on |
| `ATL0` / `ATL1` | `OK` | Linefeeds off / on |
| `ATH0` / `ATH1` | `OK` | Headers (CAN ID / legacy header, plus checksum on legacy protocols) off / on |
| `ATSPx`, `ATTPx` | `OK` | Set protocol `x` (`0` = auto). `?` for an invalid number |
| `ATSPAx`, `ATTPAx` | `OK` | Auto search starting at `x` (treated as auto) |
| `ATDP` | `AUTO, ISO 15765-4 (CAN 11/500)` | Protocol name (with `AUTO, ` when searching automatically) |
| `ATDPN` | `A6` | Protocol number (`A` prefix when automatic) |

### Accepted without effect

Answer `OK`; timing, filtering and flow-control settings don't change the
emulation:

`ATAL`, `ATNL`, `ATAT…`, `ATST…`, `ATWM…`, `ATCRA…`, `ATSH…`, `ATCAF…`,
`ATCFC…`, `ATCF…`, `ATCM…`, `ATCSM…`, `ATFCSH…`, `ATFCSD…`, `ATFCSM…`,
`ATIIA…`, `ATIB…`, `ATKW…`, `ATSW…`, `ATCP…`, `ATCEA…`, `ATJE`, `ATJS`,
`ATJHF…`, `ATM0`, `ATM1`, `ATPC`, `ATLP`, `ATR0`, `ATR1`, `ATV0`, `ATV1`,
`ATFE`, `ATSR…`, `ATTA…`.

Anything else answers `?`.

## OBD-II modes

| Request | Reply | Notes |
|---|---|---|
| `01xx` | `41 xx …` | Current data. On CAN up to six PIDs per request (`010C0D05`); on older protocols one |
| `0100`, `0120`, `0140`, `0160` | `41 00 …` | Supported PID masks, from the profile |
| `0101` | `41 01 …` | Monitor status: MIL bit and the number of stored codes |
| `03` | `43 …` | Stored codes. CAN: count byte + codes; older protocols: rows of three codes padded with `00 00` |
| `07` | `47 …` | Pending codes, same format |
| `0A` | `4A …` | Permanent codes: always empty |
| `04` | `44` | Clears stored and pending codes; every module answers |
| `0900` | `49 00 …` | Supported Mode 09 PIDs |
| `0902` | `49 02 …` | VIN (multi-frame on CAN) |
| `0904` | `49 04 …` | Calibration ID |
| `090A` | `49 0A …` | ECU name |

- With several control modules in the profile, each one that supports the
  request answers on its own line (visible with `ATH1`).
- Replies longer than one CAN frame are split ISO-TP style. With headers on
  you see the raw frames: a first frame `10 …`, then consecutive frames
  `21`, `22`… With headers off the reply looks like a real ELM327's: a byte
  count line, then numbered lines (for example `014`, then
  `0: 49 02 01 31 48 47`, `1: …`).
- A trailing odd digit (`010C1`, the "expected replies" hint) is ignored.
- The first OBD request with protocol auto prints `SEARCHING...` before the
  reply, as a real adapter does.

## Mode 01 PIDs

Default values are used when the profile does not set one.

| PID | Name | Unit | Range | Bytes | Default |
|---|---|---|---|---|---|
| `04` | Calculated engine load | % | 0–100 | 1 | 0 |
| `05` | Coolant temperature | °C | −40–215 | 1 | 40 |
| `06` | Short term fuel trim, bank 1 | % | −100–99.2 | 1 | 0 |
| `07` | Long term fuel trim, bank 1 | % | −100–99.2 | 1 | 0 |
| `0A` | Fuel pressure | kPa | 0–765 | 1 | 300 |
| `0B` | Intake manifold pressure | kPa | 0–255 | 1 | 35 |
| `0C` | Engine RPM | rpm | 0–16383.75 | 2 | 0 |
| `0D` | Vehicle speed | km/h | 0–255 | 1 | 0 |
| `0E` | Timing advance | ° | −64–63.5 | 1 | 10 |
| `0F` | Intake air temperature | °C | −40–215 | 1 | 25 |
| `10` | MAF air flow rate | g/s | 0–655.35 | 2 | 3 |
| `11` | Throttle position | % | 0–100 | 1 | 0 |
| `1C` | OBD standard | — | 0–255 | 1 | 6 |
| `1F` | Run time since engine start | s | 0–65535 | 2 | 0 |
| `21` | Distance with MIL on | km | 0–65535 | 2 | 0 |
| `2F` | Fuel tank level | % | 0–100 | 1 | 60 |
| `31` | Distance since codes cleared | km | 0–65535 | 2 | 1200 |
| `33` | Barometric pressure | kPa | 0–255 | 1 | 101 |
| `42` | Control module voltage | V | 0–65.535 | 2 | 13.7 |
| `46` | Ambient air temperature | °C | −40–215 | 1 | 20 |
| `51` | Fuel type | — | 0–255 | 1 | 1 |
| `5C` | Engine oil temperature | °C | −40–215 | 1 | 90 |
| `5E` | Engine fuel rate | L/h | 0–3276.75 | 2 | 0.8 |

Other PIDs listed in a profile answer with the raw bytes the profile gives
(see [profiles/README.md](../profiles/README.md)). PIDs the profile does not
list answer `NO DATA`.

## Protocols

| # | Protocol |
|---|---|
| 0 | Automatic |
| 1 | SAE J1850 PWM |
| 2 | SAE J1850 VPW |
| 3 | ISO 9141-2 |
| 4 | ISO 14230-4 (KWP 5BAUD) |
| 5 | ISO 14230-4 (KWP FAST) |
| 6 | ISO 15765-4 (CAN 11/500) |
| 7 | ISO 15765-4 (CAN 29/500) |
| 8 | ISO 15765-4 (CAN 11/250) |
| 9 | ISO 15765-4 (CAN 29/250) |
| A | SAE J1939 (CAN 29/250) |
| B | USER1 (CAN 11/125) |
| C | USER2 (CAN 11/50) |

The car's protocol comes from the profile or the **DTC** page. With `ATSP0`
the adapter "finds" it. Choosing a different protocol by hand makes every OBD
request fail as on a real car (see below).

## Error replies

| Reply | When |
|---|---|
| `?` | Unknown AT command, request that is not hex, invalid `ATSP` |
| `NO DATA` | PID or mode not supported; fault simulation |
| `CAN ERROR` | Manual CAN protocol (6–C) that does not match the car; fault simulation |
| `BUS INIT: ...ERROR` | Manual ISO 9141 / KWP protocol (3–5) that does not match the car |
| `UNABLE TO CONNECT` | Fault simulation (ignition off) |
| `BUFFER FULL`, `DATA ERROR`, `<RX ERROR`, `BUS ERROR`, `BUS BUSY`, `FB ERROR` | Fault simulation (bus errors) |

Fault simulation is described in [simulation.md](simulation.md#fault-simulation).
