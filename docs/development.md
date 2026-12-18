# Development

- [Build](#build)
- [Architecture](#architecture)
- [Request flow](#request-flow)
- [Source map](#source-map)
- [Tests](#tests)
- [Translations](#translations)
- [Adding a Mode 01 PID](#adding-a-mode-01-pid)
- [Adding a transport](#adding-a-transport)
- [Adding a setting that is saved](#adding-a-setting-that-is-saved)

## Build

Requirements: Qt 6.5+ (Quick, SerialPort, Network), CMake 3.16+, a C++17
compiler.

Optional Qt modules, found automatically:

| Module | Without it |
|---|---|
| Bluetooth | No BLE mode; choosing it shows a message |
| LinguistTools | English only (no Russian translation) |
| Test | No C++ tests |

```sh
cmake -B build
cmake --build build -j8
```

On macOS with Homebrew Qt: `cmake -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt)`.

| CMake option | Default | Meaning |
|---|---|---|
| `ELM_BUILD_TESTS` | `ON` | Build the tests and register them with CTest |

On macOS the app is built as a bundle, `build/Elm327-Emulator.app`, with
`cmake/Info.plist.in`: the Bluetooth and local network usage texts it carries
are required for BLE and Wi-Fi access. Run it with
`open build/Elm327-Emulator.app`; to see QML warnings in the terminal:

```sh
QT_FORCE_STDERR_LOGGING=1 ./build/Elm327-Emulator.app/Contents/MacOS/Elm327-Emulator
```

The app version comes from `project(... VERSION x.y.z)` in `CMakeLists.txt`.

## Architecture

```text
 ┌─────────── QML UI (qml/) ───────────┐
 │ pages, components, AppState          │
 └──────────────┬──────────────────────┘
                │ context properties
 ┌──────────────▼──────────────────────────────────────────────┐
 │ App layer: ConnectionManager, EcuModel, LogManager,          │
 │            DelayManager, AppSettings                         │
 └──────┬───────────────────────────────┬──────────────────────┘
        │                               │
 ┌──────▼──────┐   ITransport    ┌──────▼──────────────────────────────┐
 │ Transports  │◄───────────────►│ ElmCore (buffering, delays, drops)  │
 │ Serial/TCP/ │                 │   └ Router                          │
 │ BLE         │                 │      ├ Preprocessor                 │
 └─────────────┘                 │      ├ AtCommandHandler             │
                                 │      ├ ObdCommandHandler + PidTable │
                                 │      ├ FaultSimulator               │
                                 │      └ Formatter                    │
                                 │   EcuState, ElmConfig, StoredCodes  │
                                 └─────────────────────────────────────┘
                                   ValueSimulator writes into EcuState
```

- **`elmcore`** is a static library with no GUI: state, OBD tables, command
  handlers, the pipeline and both simulators. The tests link only to it.
- **The app target** adds the classes that need QML or I/O.
- The core never knows which transport it talks to: everything goes through
  `ITransport` (`open`, `close`, `write`, a data callback and a connection
  callback).

## Request flow

1. A transport receives bytes and passes them to `ElmCore`.
2. `ElmCore` buffers them until `\r` and processes each command.
3. `Router` cleans the request (`Preprocessor`: upper case, no spaces) and
   sends `AT…` to `AtCommandHandler`, everything else to `handleObd`.
4. `handleObd` asks `FaultSimulator` for a fault **before** running the
   request, runs `ObdCommandHandler` (which returns one or more messages per
   control module) and lets `Formatter` produce the text: echo, headers,
   spaces, ISO-TP framing, `SEARCHING...`, the prompt.
5. `Router` reports extra delay and disconnect actions; `ElmCore` waits the
   AT / OBD delay plus jitter plus the extra delay, then writes. On a
   disconnect it closes the transport and reopens it after the outage.

## Source map

| Path | What |
|---|---|
| `main.cpp` | Creates everything, loads the translation, wires the QML context |
| `src/core/ElmCore.*` | Buffering, delays, transport lifetime, connection drops |
| `src/core/ConnectionManager.*` | Start / stop for each connection type, BLE permission, messages |
| `src/core/EcuModel.*` | ECU values and the vehicle profile for QML |
| `src/core/AppSettings.*` | Saving and restoring settings (QSettings) |
| `src/core/DelayManager.*`, `LogManager.*` | Delay settings, RX/TX log |
| `src/core/pipeline/` | `Preprocessor`, `Router`, `Formatter` |
| `src/core/commands/` | AT and OBD command handlers |
| `src/core/obd/PidTable.*` | Mode 01 PIDs: names, formulas, ranges, lengths |
| `src/core/state/` | `EcuState`, `ElmConfig`, `StoredCodes`, `VehicleProfile` |
| `src/core/sim/` | `FaultSimulator`, `ValueSimulator` |
| `src/io/` | `SerialTransport`, `TcpTransport`, `BleTransport` |
| `qml/AppState.qml` | UI state shared by all pages |
| `qml/components/ParamDefs.qml` | Tiles, scenarios, delay presets, AT reference |
| `qml/pages/` | One file per page |
| `i18n/` | Translations |
| `profiles/` | Vehicle profiles and the recording guide |
| `tools/log2profile.py` | Terminal log → profile |
| `tests/` | Tests and test data |

## Tests

```sh
cmake --build build && ctest --test-dir build --output-on-failure
```

| Test | File | Covers |
|---|---|---|
| `elmcore` | `tests/tst_elmcore.cpp` | AT commands, Mode 01/03/04/07/09, masks, headers, multi-frame, protocols, profiles, faults, value modes |
| `transport` | `tests/tst_transport.cpp` | The core over a real TCP socket: one client, faults, delays, drops |
| `settings` | `tests/tst_settings.cpp` | Saving and restoring settings (in a temporary INI file) |
| `log2profile` | `tests/test_log2profile.py` | The profile script against logs in `tests/data/` |
| `selftest`, `selftest-ru` | `src/app/SelfTest.cpp` | The whole app without a window, in English and Russian (see below) |

### Self-test of the whole app

```sh
QT_QPA_PLATFORM=offscreen ./build/Elm327-Emulator.app/Contents/MacOS/Elm327-Emulator --self-test
# Linux / Windows: ./build/Elm327-Emulator --self-test   (add "ru" for Russian)
```

It starts the real interface on temporary settings (your own settings are
not touched) and runs about 140 checks:

- every page at three window sizes, both themes, every overlay;
- hover over every chip in a wrapped row (scenarios, delay profiles):
  the chip lifts but stays in its row;
- value modes, ranges and scenarios;
- bundled profiles load; broken profiles are refused with a message;
- logs: pause, export, export errors;
- Wi-Fi: a real TCP client, every kind of request, split and batched
  commands, a second client refused, reconnects, restart on the same port;
- connection errors: bad port numbers, a foreign IP address, a busy port;
- every fault over TCP, a connection drop and recovery;
- serial: missing port, a real pseudo terminal, the port vanishing;
- robustness: a client leaving with a reply pending, a half-typed command,
  a 20 000-byte line, binary garbage, 300 commands in one write, codes and
  `04`, a profile change while connected, 20 quick start / stop cycles;
- settings saved and reset;
- **any QML warning, including during shutdown, fails the run.**

It prints `ok` / `FAIL` per check and exits with 1 on any failure.

Run one C++ test function: `./build/tst_elmcore valueDriveMode`. The simulators take a seed
(`setSeed`) and a manual `tick(ms)`, so tests are deterministic.

## Translations

UI strings are English in the source (`qsTr()` in QML, `tr()` in C++). The
Russian translation is `i18n/elm327-emulator_ru.ts`; the build compiles it
into the app.

After changing UI text:

```sh
cmake --build build --target update_translations
```

Open the `.ts` file in Qt Linguist (or any editor), translate the entries
marked `unfinished`, rebuild. Placeholders (`%1`) must stay.

To add a language: add `i18n/elm327-emulator_<code>.ts` to `TS_FILES` in
`CMakeLists.txt`, add it to the language picker on `SettingsPage.qml`, run
`update_translations`, translate.

## Adding a Mode 01 PID

1. Add a row to the table in `src/core/obd/PidTable.cpp`: PID, key, name,
   unit, byte count, scale, offset, minimum, maximum, step, default.
2. Check the length entry in the `lengths` array (used for masks and raw
   PIDs).
3. Optional: a tile in `qml/components/ParamDefs.qml`, and Drive behaviour in
   `ValueSimulator::stepDrive`.
4. Add a test in `tests/tst_elmcore.cpp`.
5. If `tools/log2profile.py` should read it, add the formula to `FORMULAS`.

## Adding a transport

1. Implement `ITransport` in `src/io/` (see `TcpTransport` for a server that
   keeps running while clients come and go).
2. Call the connection callback with `false` only when the transport itself
   is lost, not when a client leaves.
3. Add a mode to `ConnectionManager::toggleConnection` and a choice on
   `ConnectionPage.qml`.
4. Add the files to the app target in `CMakeLists.txt`.

## Adding a setting that is saved

1. Give the owning object a `Q_PROPERTY` with a change signal.
2. In `AppSettings`: read it in `restore()`, save it in a slot connected in
   `connectSaving()`, reset it in `resetAll()`.
3. List it on `SettingsPage.qml` under "Saved between launches".
4. Cover it in `tests/tst_settings.cpp`.

UI-only settings (theme, connection fields) use QML `Settings` in
`Main.qml` / `AppState.qml`.
