# Connections

The emulator speaks the same ELM327 text protocol over every transport:
commands end with `\r` (carriage return), every reply ends with the `>`
prompt. Read until `>` to get one whole reply. Pick the transport
on the **Connect** page.

- [Serial / USB / virtual COM](#serial--usb--virtual-com)
- [Wi-Fi (TCP server)](#wi-fi-tcp-server)
- [Bluetooth LE](#bluetooth-le)
- [Bluetooth Classic](#bluetooth-classic)
- [Connecting an ESP32](#connecting-an-esp32)
- [Troubleshooting](#troubleshooting)

## Serial / USB / virtual COM

Modes **USB / COM** and **Bluetooth** (a Bluetooth serial port the OS already
created) open a serial port.

1. Pick the port. On macOS use the `/dev/cu.*` device, not `/dev/tty.*`.
2. Pick the baud rate: 9600, 38400 (default, like most adapters), 115200,
   230400 or 500000. It must match the client's.
3. Slide to start.

### Without hardware: a virtual port pair

**macOS / Linux**: `socat` creates two connected ports:

```sh
socat -d -d pty,raw,echo=0 pty,raw,echo=0
```

It prints two paths, for example `/dev/ttys004` and `/dev/ttys005`. Open one
in the emulator (type the path if the list doesn't show it) and the other in
your app or terminal:

```sh
screen /dev/ttys005 38400
```

Type `ATZ` and press Enter; the emulator answers `ELM327 v1.5`.

**Windows**: create a pair with com0com (for example `COM5` ↔ `COM6`),
open `COM5` in the emulator and `COM6` in your app.

## Wi-Fi (TCP server)

Real Wi-Fi ELM327 adapters are TCP servers, usually at `192.168.0.10:35000`.
The emulator does the same on your computer.

1. Choose **Wi-Fi**.
2. **Listen on**: `0.0.0.0` accepts connections on every network; or type
   one of this computer's addresses to listen on that network only.
3. **Port**: `35000` is what most apps expect.
4. Start. The page shows the addresses to use (`192.168.1.23:35000` and so on)
   and whether a client is connected.
5. In your app, replace `192.168.0.10:35000` with that address. The phone or
   board must be on the same network as the computer.

Like a real adapter, one client at a time is served; a second one is
refused until the first disconnects. A client disconnecting does not stop the
server. Adapter settings (`ATE0`, `ATH1`, protocol…) stay for the next client,
as on a real Wi-Fi adapter, but a half-sent command or a reply still waiting
for its delay is dropped when the client leaves.

Try it from a terminal:

```sh
nc 127.0.0.1 35000
```

On macOS, allow incoming connections if the firewall asks. If the server
fails to start, the port is busy or the address is not this computer's.

## Bluetooth LE

Most cheap BLE OBD adapters ("OBDII", "Vgate", "Veepeak", "IOS-Vlink") expose
one GATT service with a notify characteristic for replies and a write
characteristic for commands. The emulator does the same.

| Layout | Service | Replies (notify) | Commands (write / write without response) |
|---|---|---|---|
| **FFF0** (default) | `0xFFF0` | `0xFFF1` | `0xFFF2` |
| **FFE0** | `0xFFE0` | `0xFFE1` | `0xFFE1` (same characteristic) |

Full 128-bit forms: `0000fff0-0000-1000-8000-00805f9b34fb` and so on.

1. Choose **BLE**, set the **device name** (`OBDII` by default, 20 characters
   at most) and the layout your client expects.
2. Start. The computer advertises the name and the service UUID.
3. The client connects, subscribes to notifications on the reply
   characteristic, and writes commands ending with `\r`.

Replies longer than one BLE packet are split into several notifications
(MTU − 3 bytes each, 20 bytes by default), as on real adapters. Collect
notifications until `>` arrives.

**macOS notes**

- Run the app bundle: `open build/Elm327-Emulator.app`. Started as a bare
  binary, macOS may refuse Bluetooth access.
- The first start asks for Bluetooth access. If it was refused: System
  Settings → Privacy & Security → Bluetooth, turn the emulator on.
- macOS decides what goes into the advertisement; some scanners show the
  computer's name until they connect. Search by service UUID if the name
  does not appear.

**Status**: BLE is built on Qt Bluetooth and has not yet been tested with
every client. Report what works for you.

## Bluetooth Classic

Bluetooth Classic adapters (SPP, the "HC-05" style) show up on the computer
as a serial port once paired. The emulator cannot act as an SPP device by
itself. To test a client that needs SPP, pair the client side with the
computer so that the OS creates a serial port, and open that port in
**Bluetooth** mode. An ESP32-C3 has no Bluetooth Classic, so use BLE, Wi-Fi or
USB with it.

## Connecting an ESP32

During development the board can talk to the emulator in three ways.

### Over USB / UART

Connect the ESP32's UART to the computer through a USB-serial adapter (or use
the board's USB port if your firmware talks ELM327 over it). Open that port in
**USB / COM** mode with the baud rate your firmware uses. Your firmware sends
`ATZ\r`, `010C\r`… and reads until `>`.

### Over Wi-Fi

Use **Wi-Fi** mode and connect with `WiFiClient` (Arduino core):

```cpp
#include <WiFi.h>

WiFiClient elm;

String ask(const char* cmd, uint32_t timeoutMs = 2000) {
  elm.print(cmd);
  elm.print('\r');
  String reply;
  uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    while (elm.available()) {
      char c = elm.read();
      if (c == '>') return reply;   // the prompt ends a reply
      reply += c;
    }
    delay(1);
  }
  return reply;                     // timeout: no '>'
}

void setup() {
  Serial.begin(115200);
  WiFi.begin("your-ssid", "your-password");
  while (WiFi.status() != WL_CONNECTED) delay(200);
  elm.connect("192.168.1.23", 35000);   // the address from the Connect page
  ask("ATZ"); ask("ATE0"); ask("ATSP0");
}

void loop() {
  Serial.println(ask("010C"));          // e.g. "41 0C 1A F8"
  delay(500);
}
```

The [ELMduino](https://github.com/PowerBroker2/ELMduino) library works on top of
any Arduino `Stream`, including `WiFiClient`.

### Over BLE

Scan for the device name or service `FFF0`, connect, subscribe to `FFF1`
and write to `FFF2` (or use `FFE1` for both with the FFE0 layout). Collect
notification payloads into a buffer until `>`; then the buffer holds one full
reply. NimBLE-Arduino and the ESP-IDF BLE client both work this way.

When you switch to a real adapter later, only the address or the name
changes; the protocol stays the same.

### Making the firmware robust

Turn on the **Faults** page with the **Flaky Bluetooth** preset and check that
your firmware:

- has a read timeout and does not hang when `>` never comes;
- treats `NO DATA`, `UNABLE TO CONNECT`, `CAN ERROR`… as errors, not values;
- ignores a reply that does not parse;
- reconnects after the connection drops.

## Troubleshooting

| Symptom | Check |
|---|---|
| No reply at all | Commands must end with `\r`. Baud rate (serial). Is the **Faults** switch on? |
| `?` in reply | The emulator does not know that AT command. See [protocol.md](protocol.md). |
| `NO DATA` for a PID | The loaded profile does not list it. Load another profile or edit it. |
| Wi-Fi client cannot connect | Same network? Address from the Connect page, not `192.168.0.10`. Firewall prompt. Only one client at a time. |
| BLE device not found | Start the server first. Bluetooth permission. Search by service UUID. |
| Garbled replies over serial | Baud rate mismatch. |
