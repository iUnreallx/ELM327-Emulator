## Roadmap

### Core Architecture

- [x] ~~Separate ELM327 protocol logic from the transport layer~~
- [x] ~~Add a transport-independent emulator core~~
- [x] ~~Implement buffered input and command boundary handling~~
- [x] ~~Add persistent ELM327 session state~~
- [x] ~~Add centralized response formatting~~
- [x] ~~Add structured OBD2 PID handling~~
- [x] ~~Add supported PID discovery through Mode `01 PID 00`~~

### Vehicle Data

- [x] ~~Add engine RPM — `010C`~~
- [x] ~~Add vehicle speed — `010D`~~
- [x] ~~Add coolant temperature — `0105`~~
- [x] ~~Add battery voltage — `ATRV`~~
- [x] ~~Add calculated engine load — `0104`~~
- [x] ~~Add throttle position — `0111`~~
- [x] ~~Add more standard OBD2 parameters and control cards~~
- [x] ~~Add supported PID masks for ranges `0120`, `0140`, and later ranges~~
- [x] ~~Add configurable vehicle and ECU profiles~~

### Value Simulation

- [x] ~~Add manual, random, and automatic value modes~~
- [x] ~~Add configurable minimum and maximum values~~
- [x] ~~Add smooth value transitions instead of instant random jumps~~
- [x] ~~Add linked parameter simulation for RPM, throttle, speed, and engine load~~
- [x] ~~Add reusable driving scenarios such as idle, acceleration, cruising, and braking~~

### Response Simulation

- [x] ~~Add configurable AT command delay~~
- [x] ~~Add configurable OBD2 response delay~~
- [x] ~~Add random response jitter~~
- [x] ~~Add configurable probability of delayed responses~~
- [x] ~~Add timeout and no-response simulation~~
- [x] ~~Add `NO DATA`, `UNABLE TO CONNECT`, and bus error simulation~~
- [x] ~~Add malformed and incomplete response simulation~~
- [x] ~~Add connection interruption scenarios~~

### Multi-Frame Responses

- [x] ~~Refactor command handlers to return one or multiple response frames~~
- [x] ~~Add multiline response formatting~~
- [x] ~~Add ISO-TP-style CAN frame segmentation~~
- [x] ~~Add Mode `09 PID 02` VIN responses~~
- [x] ~~Add configurable VIN and vehicle information~~
- [x] ~~Support responses from multiple ECUs~~

### Diagnostic Trouble Codes

- [x] ~~Add configurable stored DTCs~~
- [x] ~~Add Mode `03` stored DTC responses~~
- [x] ~~Add Mode `04` DTC clearing~~
- [x] ~~Add Mode `07` pending DTC responses~~
- [x] ~~Add MIL / Check Engine status simulation~~
- [x] ~~Build a DTC management page~~

### Transport Layer

- [x] ~~Add serial and virtual COM-port communication~~
- [x] ~~Introduce a reusable transport interface~~
- [x] ~~Add TCP server transport for Wi-Fi connections~~
- [ ] Add native Bluetooth transport — *partly: Bluetooth LE peripheral (FFF0 / FFE0) is built, not yet checked with a real client; no Bluetooth Classic (SPP)*
- [x] ~~Allow transport-specific configuration without changing the emulator core~~

### Interface

- [x] ~~Add vehicle parameter cards~~
- [x] ~~Add connection management page~~
- [x] ~~Add RX/TX logs with pause, clear, and export controls~~
- [x] ~~Add response delay configuration page~~
- [x] ~~Add simulation and error configuration page~~
- [x] ~~Add DTC management page~~
- [x] ~~Add vehicle profile management~~
- [x] ~~Add application settings~~
- [x] ~~Add language selection and localization~~
- [x] ~~Save UI and emulator settings between launches~~

### Quality and Testing

- [x] ~~Add a Python tool that builds a vehicle profile from an ELM327 terminal log~~

- [x] ~~Add automated tests for AT commands~~
- [x] ~~Add automated tests for PID encoding~~
- [x] ~~Add tests for supported PID masks~~
- [x] ~~Add tests for response formatting~~
- [x] ~~Add tests for buffered and multiline commands~~
- [x] ~~Add tests for VIN and multi-frame responses~~
- [x] ~~Add an end-to-end self-test of the whole app (UI, Wi-Fi, serial, faults, shutdown)~~
- [ ] Add end-to-end compatibility tests with ReDrive — *TCP end-to-end tests exist (tests/tst_transport.cpp); ReDrive itself is not covered*