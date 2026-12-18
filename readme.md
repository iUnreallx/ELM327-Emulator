<a id="readme"></a>
<div align="center">

![ELM327 Emulator](design-assets/elm-logo-3.png)

![C++](https://img.shields.io/badge/C++-17/20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![Qt](https://img.shields.io/badge/Qt-6-41CD52?style=for-the-badge&logo=qt&logoColor=white)
![QML](https://img.shields.io/badge/QML-UI-41CD52?style=for-the-badge&logo=qt&logoColor=white)
![ELM327](https://img.shields.io/badge/ELM327-Emulator-FF9F0A?style=for-the-badge)
![Contributions Welcome](https://img.shields.io/badge/Contributions-Welcome-22C55E?style=for-the-badge)
![Issues](https://img.shields.io/github/issues/iUnreallx/ELM327-Emulator?style=for-the-badge)
![Stars](https://img.shields.io/github/stars/iUnreallx/ELM327-Emulator?style=for-the-badge)

</div>

# ELM327 Emulator

> **ELM327 Emulator** is a lightweight open-source desktop tool for simulating ELM327 adapter responses without real vehicle hardware.

It allows developers to test OBD2 dashboards, diagnostic tools, and serial communication logic in a controlled virtual environment.

## About The Project

**ELM327 Emulator** was created to simplify development and testing of OBD2-based applications.

Instead of connecting to a real car and physical ELM327 adapter every time, the emulator provides predictable diagnostic responses through a serial interface.

The project is useful for:

- testing OBD2 dashboards;
- debugging ELM327 command handling;
- simulating vehicle telemetry;
- developing without real hardware;
- learning how ELM327 / OBD2 communication works.

## Key Features

- **ELM327 and OBD2 Command Simulation**  
  Handles common AT commands (`ATZ`, `ATE`, `ATH`, `ATS`, `ATSP`, `ATDP`, `ATRV`…), Mode 01 with up to six PIDs per request, supported PID masks (`0100`, `0120`…), stored codes (`03`, `07`, `0A`), clearing codes (`04`) and vehicle information (`0902` VIN, `0904` calibration ID, `090A` module name).

- **Real Adapter Behaviour**  
  `SEARCHING...` on the first request, headers on/off, spaces on/off, multi-frame ISO-TP replies, several control modules answering one request, and both CAN (11/29-bit) and legacy protocols (J1850, ISO 9141, KWP) with their headers and checksums.

- **Vehicle Profiles**  
  A JSON profile makes the emulator answer like a specific car: protocol, control modules, supported PIDs, VIN, fault codes and start values. A script builds a profile from a terminal log recorded in your car.

- **Live Vehicle Data Emulation**  
  Simulates engine RPM, vehicle speed, coolant temperature, battery voltage, engine load, throttle position and every other PID with a formula, editable while the emulator runs. Three value modes: **Manual**, **Random** (each value wanders inside its range) and **Drive** (speed drives RPM, load, throttle, MAF and fuel use). Per-PID minimum and maximum, and smooth transitions between scenarios.

- **Fault Simulation**  
  The **Faults** page breaks the adapter on purpose: no response, `UNABLE TO CONNECT`, `NO DATA`, bus errors (`CAN ERROR`, `BUFFER FULL`, `BUS BUSY`…), incomplete and malformed replies, late replies and connection drops, each with its own probability.

- **Configurable Response Timing**  
  Allows separate delays for AT commands and OBD2 requests, including optional random jitter.

- **Serial, Wi-Fi and Bluetooth LE**  
  Serial / virtual COM ports with a selectable baud rate; a TCP server like a Wi-Fi ELM327 (`192.168.0.10:35000`-style); and a Bluetooth LE peripheral with the usual clone layouts (`FFF0` → notify `FFF1`, write `FFF2`, or `FFE0` / `FFE1`).

- **Live Request and Response Logs**  
  Displays RX and TX traffic with pause, clear, auto-scroll, and export controls.

- **Qt/QML Desktop Interface**  
  Pages for connection, parameters, vehicle profile, stored and pending codes, faults, delays, logs and settings. English and Russian; delays, faults, value modes, ranges and connection settings are kept between launches.

- **Modular Architecture**  
  Separates transport, command handling, request routing, formatting, ECU state, and UI logic for easier future expansion.

## Documentation

| Guide | What is inside |
|---|---|
| [User guide](docs/user-guide.md) | Every page, the command palette, what is saved |
| [Connections](docs/connections.md) | Serial / virtual COM, Wi-Fi, Bluetooth LE, an ESP32 example |
| [Simulation](docs/simulation.md) | Value modes, ranges, scenarios, delays, fault simulation |
| [Protocol reference](docs/protocol.md) | AT commands, OBD-II modes and PIDs, error replies |
| [Vehicle profiles](profiles/README.md) | Bundled car profiles (Nissan Note E12, Solaris, Vesta, Granta), profile format, recording one from your car |
| [Development](docs/development.md) | Architecture, tests, self-test, translations, extending |

## UI
![Overview](screenshots/overview.png)

| Connection | Parameters |
|---|---|
| ![Connection](screenshots/connection.png) | ![Parameters](screenshots/parameters.png) |

![AT commands](screenshots/at-commands.png)


## Built With

- **C++17** — core logic, command handling, ECU state, and transport layer
- **Qt 6** — application framework
- **Qt Quick / QML** — desktop user interface
- **CMake** — project configuration and build system

## Why ELM327 Emulator?

Testing OBD2 applications usually requires:

1. a car;
2. an ELM327 adapter;
3. a stable connection;
4. repeated manual testing.

**This emulator removes that dependency.**

It gives developers a simple virtual environment where they can test how their application reacts to diagnostic commands and changing vehicle data.

## Installation and Setup

To build the project, you need:

- Qt 6.5 or newer (Quick, SerialPort, Network; optional: Bluetooth for BLE, LinguistTools for the Russian translation, Test for the unit tests);
- CMake 3.16 or newer;
- a C++ compiler;
- Python 3 (optional) for `tools/log2profile.py` and its tests.

### 1. Clone the repository

```sh
git clone https://github.com/iUnreallx/ELM327-Emulator.git
```

### 2. Open the project

```sh
cd ELM327-Emulator
```

### 3. Build with CMake

```sh
cmake -B build
cmake --build build
```

### 4. Run the application

```sh
open build/Elm327-Emulator.app   # macOS (an app bundle: needed for Bluetooth access)
./build/Elm327-Emulator          # Linux
build\Elm327-Emulator.exe        # Windows
```

On macOS the first BLE start asks for Bluetooth access; if it was refused,
allow it in System Settings → Privacy & Security → Bluetooth.

**Wi-Fi mode.** Listen on `0.0.0.0` (all networks) and point your app or ESP32
at this computer's IP and port, shown on the Connection page, instead of
`192.168.0.10:35000`. One client at a time, like a real adapter.

**BLE mode.** The computer advertises under the device name you set
(`OBDII` by default). Pick the characteristic layout your client expects.

On macOS and Linux the serial port is a device path, for example
`/dev/cu.usbmodem1101` or `/dev/ttyUSB0`. To try the emulator without
hardware, create a virtual port pair:

```sh
socat -d -d pty,raw,echo=0 pty,raw,echo=0
```

Connect the emulator to one of the printed paths and your application to the other.

## Repository Structure

```text
ELM327-Emulator/
├── qml/                                # Qt Quick user interface
│   ├── Main.qml                        # Main window and page navigation
│   ├── components/                     # Reusable controls (panels, sliders, gauges, logs…)
│   ├── pages/
│   │   ├── OverviewPage.qml            # Status and primary vehicle data
│   │   ├── ConnectionPage.qml          # Serial, Wi-Fi (TCP) and BLE connection
│   │   ├── CardsPage.qml               # Simulated vehicle parameters
│   │   ├── VehiclePage.qml             # Vehicle profile: load, modules, PID values
│   │   ├── DtcPage.qml                 # Stored / pending codes and vehicle protocol
│   │   ├── SimulationPage.qml          # Fault simulation
│   │   ├── AtPage.qml                  # AT command reference
│   │   ├── LogsPage.qml                # Full RX/TX log view
│   │   ├── DelayPage.qml               # Response delay and jitter controls
│   │   └── SettingsPage.qml            # Theme, language, startup, reset
│   └── assets/                         # Fonts and icons
│
├── src/
│   ├── core/
│   │   ├── ElmCore.*                   # Request processing coordinator
│   │   ├── EcuModel.*                  # ECU data and profiles exposed to QML
│   │   ├── ConnectionManager.*         # Connection lifecycle management
│   │   ├── LogManager.*                # RX/TX logging and export
│   │   ├── DelayManager.*              # Response delay and jitter settings
│   │   ├── AppSettings.*               # Settings saved between launches
│   │   ├── sim/                        # FaultSimulator, ValueSimulator
│   │   ├── commands/                   # AT and OBD2 command handlers
│   │   ├── pipeline/                   # Preprocessor, Router, Formatter
│   │   ├── obd/PidTable.*              # Mode 01 PIDs: formulas, ranges, lengths
│   │   ├── state/                      # ECU state, ELM327 settings, stored codes,
│   │   │                               #   vehicle profile loader
│   │   └── interfaces/ITransport.h     # Transport abstraction
│   ├── io/                             # Serial, TCP and BLE transports
│   └── app/SelfTest.*                  # --self-test: the whole app, checked end to end
├── i18n/                               # Translations (Russian)
├── cmake/Info.plist.in                 # macOS bundle info (Bluetooth usage text)
│
├── docs/                               # User, connection, simulation, protocol, dev guides
├── profiles/                           # Vehicle profiles and the guide to recording one
├── tools/log2profile.py                # Terminal log -> vehicle profile
├── tests/                              # Core unit tests (Qt Test) and script tests
├── main.cpp                            # Application entry point
├── CMakeLists.txt                      # App, elmcore library and tests
└── LICENSE                             # MIT license
```

## How It Works?

The emulator receives **ELM327 / OBD2** commands through a transport interface and returns simulated responses.

Serial ports, a TCP server (Wi-Fi) and Bluetooth LE all plug into the same core.

Basic flow:

```text
OBD2 Application
        ↓
Transport Layer
        ↓
ELM327 Emulator Core
        ↓
Simulated OBD2 Response
```
## Example Commands

```text
0100    # Supported PIDs (01–20)
0104    # Calculated engine load
0105    # Coolant temperature
010C    # Engine RPM
010D    # Vehicle speed
0111    # Throttle position

ATRV    # Battery voltage
ATZ     # Reset the ELM327 session
0902    # VIN
03      # Stored trouble codes
07      # Pending trouble codes
04      # Clear trouble codes
```

The full list, with replies and error messages, is in
[docs/protocol.md](docs/protocol.md).
## Vehicle Profiles

A JSON profile makes the emulator answer like a specific car: protocol,
control modules, supported PIDs, VIN, fault codes and start values. Load one
on the **Vehicle** page; the last loaded profile is restored on the next start.

To make a profile of your own car:

1. Connect a real ELM327 adapter to a serial terminal and run the command
   list from [profiles/README.md](profiles/README.md) (Step 3) with the
   ignition on. Save the terminal output to a file.
2. Turn the log into a profile:

   ```sh
   python3 tools/log2profile.py car-log.txt -o profiles/my-car.json --name "My car"
   ```

   Add `--hide-vin` to replace your VIN with a sample one before sharing the profile.
3. Load `profiles/my-car.json` on the **Vehicle** page.

The format, the bundled examples and the step-by-step guide are in
[profiles/README.md](profiles/README.md).

## Translations

Strings are in `i18n/elm327-emulator_ru.ts`. After changing UI text:

```sh
cmake --build build --target update_translations
```

then translate the new entries (Qt Linguist or any editor) and rebuild.

## Tests

```bash
cmake --build build && ctest --test-dir build --output-on-failure
```

- `elmcore` — the emulator core (Qt Test): AT commands, Mode 01/03/04/07/09,
  headers, multi-frame replies, protocols and every bundled profile.
- `transport` — the emulator over a real TCP socket: client handling,
  faults, delays and connection drops.
- `settings` — saving and restoring settings.
- `selftest`, `selftest-ru` — the whole app without a window (about 130
  checks): every page, Wi-Fi with a real client, serial over a pseudo
  terminal, every fault, bad input, shutdown. Any QML warning fails it.
  See [docs/development.md](docs/development.md#self-test-of-the-whole-app).
- `log2profile` — the profile script against logs in several formats;
  runs when Python 3 is found.

Turn the tests off with `-DELM_BUILD_TESTS=OFF`.

## Roadmap

The full project roadmap is available in [ROADMAP.md](ROADMAP.md).


## Contributing ❤️

Contributions are welcome.

If you want to improve the emulator:

1. Fork the repository.
2. Create a new branch.

```sh
git checkout -b feature/my-amazing-elm-feature
```

3. Commit your changes.

```sh
git commit -m "Add my my-amazing-elm-feature"
```

4. Push the branch.

```sh
git push origin feature/my-amazing-elm-feature
```

5. Open a Pull Request.

## License

The project is distributed under the MIT license. See the [LICENSE](LICENSE) file for details.

## Contact

GitHub: [@iUnreallx](https://github.com/iUnreallx)

Project Link: [https://github.com/iUnreallx/ELM327-Emulator](https://github.com/iUnreallx/ELM327-Emulator)
<p align="right">(<a href="#readme">back to top</a>)</p>
