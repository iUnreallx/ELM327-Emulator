# Simulation

How the emulator makes values move, how fast it answers and how it fails.

- [Value modes](#value-modes)
- [Ranges](#ranges)
- [Scenarios and smooth transitions](#scenarios-and-smooth-transitions)
- [Response delays](#response-delays)
- [Fault simulation](#fault-simulation)

## Value modes

Choose the mode on the **Params** page (scenario panel) or on the **Vehicle**
page. The mode is saved between launches.

### Manual

Values stay where you put them: tiles, sliders, the command palette
(`speed 120`) or a scenario.

### Random

Each value wanders inside its [range](#ranges): it picks a random target,
glides to it, waits, then picks the next one. Values change at different
moments, not all at once. How long a glide takes follows the
**Smooth transitions** setting (at least 0.3 s).

Values that are facts about the car, not measurements, stay put: OBD standard
(`1C`), fuel type (`51`), run time (`1F`), distance with MIL on (`21`) and
distance since codes cleared (`31`).

### Drive

A linked drive that loops through acceleration, cruising and braking:

| PID | How it follows the drive |
|---|---|
| Speed `0D` | Follows the drive intensity, up to 200 km/h (or your range) |
| RPM `0C` | Six gears: rises within a gear, drops on a shift; ~800 rpm idle when stopped |
| Throttle `11`, load `04` | Follow the intensity; load follows throttle |
| MAF `10`, MAP `0B`, timing `0E` | Computed from RPM and load (≈2 L engine) |
| Fuel rate `5E` | From MAF at a stoichiometric mixture |
| Short term fuel trim `06` | Swings around 0 by ±2.5 % |
| Coolant `05`, oil `5C`, intake `0F` | Change slowly toward a temperature that depends on the load |
| Voltage `42` | 13.65–14.15 V |
| Run time `1F`, distance `31` | Count up |
| Fuel level `2F` | Goes down, refills at the bottom of the range |

All values stay inside their ranges. While a scenario glide is running, Drive
does not touch the values the scenario is moving.

## Ranges

Every PID has its OBD-II range (for example speed 0–255 km/h). On the
**Vehicle** page turn **Ranges** on to set your own minimum and maximum per
PID. Random and Drive stay inside them, scenario targets are clipped to
them, and setting a range pulls the current value inside it. A range as wide as the OBD-II one counts as "no custom range".
**Reset ranges** removes all custom ranges. Custom ranges are saved between
launches.

## Scenarios and smooth transitions

Scenarios set several values at once:

| Scenario | Speed | RPM | Coolant | Voltage | Load | Throttle |
|---|---|---|---|---|---|---|
| Idle | 0 | 800 | 90 °C | 14.1 V | 18 % | 12 % |
| City | 46 | 2100 | 92 °C | 14.0 V | 42 % | 28 % |
| Highway | 118 | 3100 | 94 °C | 14.2 V | 56 % | 38 % |
| Overheat | 60 | 2600 | 118 °C | 13.6 V | 70 % | 44 % |
| Redline | 210 | 7400 | 104 °C | 13.8 V | 96 % | 92 % |

Picking a scenario switches to **Manual** and glides each value to its target
with an ease-in-out curve. **Smooth transitions** sets the glide time (0–10 s,
default 1.2 s). At 0 the values jump.

## Response delays

Set on the **Delay** page.

| Setting | Default | Applies to |
|---|---|---|
| AT command delay | 500 ms | Every `AT…` command |
| PID request delay | 50 ms | Every OBD request |
| Jitter | 0 ms | A random ± added to both |

The fault simulator's **late reply** adds its delay on top of these.

## Fault simulation

Set on the **Faults** page. Faults apply only to OBD requests (two or more hex
digits such as `010C`, `03`, `0902`). AT commands always answer normally, so a
client can always reset the adapter.

### How a fault is chosen

For each OBD request the emulator rolls two dice:

1. **Late reply**: with its own probability the reply (whatever it is)
   comes later by **Extra delay** ms.
2. **One fault** from the list below. Percentages add up in this order:
   no response, connection drop, unable to connect, no data, bus error,
   incomplete, malformed. If the total goes above 100 %, the faults lower in
   the list never happen (the page warns about it).

The fault is chosen before the request runs: a failed `04` does not clear the
codes.

### What each fault looks like

| Fault | Client receives | Real-world cause |
|---|---|---|
| **No response** | Nothing at all, no `>` | Adapter hung, packet lost |
| **Connection drop** | Nothing; the port closes and reopens after **Outage** ms (default 3 s) | Adapter unplugged, Bluetooth link lost |
| **Unable to connect** | `UNABLE TO CONNECT` (after `SEARCHING...` with auto protocol). The protocol stays "not found", so the next request searches again | Ignition off |
| **No data** | `NO DATA` | ECU did not answer in time |
| **Bus error** | CAN: `CAN ERROR`, `BUFFER FULL`, `DATA ERROR` or `<RX ERROR`. Older protocols: `BUS ERROR`, `BUS BUSY`, `DATA ERROR` or `FB ERROR` | Wiring, noise, wrong protocol |
| **Incomplete** | The normal reply cut at a random point, no `>` | Lost packet mid-reply |
| **Malformed** | The normal reply with one letter or digit replaced by another character (`0`–`9`, `A`–`Z`, `?`, `#`). The echo and `SEARCHING...` stay intact | Noise, a bad clone |

After a connection drop, the first request searches for the protocol again
(`SEARCHING...`), as a real adapter does after power-up.

**Drop the connection now** triggers a drop at once, whatever the
percentages are.

### Presets

| Preset | Settings |
|---|---|
| Stable | Everything 0 |
| Flaky Bluetooth | Late reply 15 % (+1500 ms), no response 3 %, incomplete 3 %, malformed 2 %, drop 1 % (3 s outage) |
| Bad wiring | Bus error 10 %, malformed 5 %, no data 5 % |
| Slow ECU | Late reply 50 % (+800 ms), no data 5 % |
| Ignition off | Unable to connect 100 % |

### Saving

The percentages and times are saved between launches. The master switch is
not: it starts **off**, so the emulator never starts broken by surprise.
