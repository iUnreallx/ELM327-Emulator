#!/usr/bin/env python3
"""Build an ELM327 Emulator vehicle profile from an ELM327 terminal log.

Record the log as described in profiles/README.md (Step 3), then:

    python3 tools/log2profile.py car-log.txt -o profiles/my-car.json --name "My car"

The log is the plain text a terminal saved: commands, replies and '>'
prompts. Timestamps ("14:03:22.123 ..."), echo (ATE1), spaces off (ATS0)
and headers on or off (ATH1 / ATH0) are all understood. Lines that are not
part of the ELM327 conversation are ignored.

Only the standard library is used.
"""

import argparse
import json
import re
import sys

# PIDs with a formula in the emulator (src/core/obd/PidTable.cpp):
# pid: (key, scale, offset, bytes). value = raw * scale + offset.
FORMULAS = {
    0x04: ("load", 100 / 255, 0, 1),
    0x05: ("coolant", 1, -40, 1),
    0x06: ("stft", 100 / 128, -100, 1),
    0x07: ("ltft", 100 / 128, -100, 1),
    0x0A: ("fuelPressure", 3, 0, 1),
    0x0B: ("map", 1, 0, 1),
    0x0C: ("rpm", 0.25, 0, 2),
    0x0D: ("speed", 1, 0, 1),
    0x0E: ("timing", 0.5, -64, 1),
    0x0F: ("intakeTemp", 1, -40, 1),
    0x10: ("maf", 0.01, 0, 2),
    0x11: ("throttle", 100 / 255, 0, 1),
    0x1C: ("obdStandard", 1, 0, 1),
    0x1F: ("runTime", 1, 0, 2),
    0x21: ("distanceMil", 1, 0, 2),
    0x2F: ("fuelLevel", 100 / 255, 0, 1),
    0x31: ("distanceCleared", 1, 0, 2),
    0x33: ("baro", 1, 0, 1),
    0x42: ("voltage", 0.001, 0, 2),
    0x46: ("ambientTemp", 1, -40, 1),
    0x51: ("fuelType", 1, 0, 1),
    0x5C: ("oilTemp", 1, -40, 1),
    0x5E: ("fuelRate", 0.05, 0, 2),
}

# Names the emulator answers to 090A when the car did not tell its own.
KNOWN_MODULES = {"7E8": "ECM-EngineControl", "7E9": "TCM-TransmissionCtrl"}

SAMPLE_VIN = "1HGBH41JXMN109186"

TIMESTAMP = re.compile(r"^\[?\d{1,2}:\d{2}:\d{2}(?:[.,]\d+)?\]?\s*")
AT_COMMAND = re.compile(r"^AT[A-Z0-9@]*$")
# 01/09 need a PID (so a multi-frame length line like "014" is not a command);
# the optional last digit is the ELM327 response count ("010C1").
OBD_COMMAND = re.compile(r"^(?:0[19](?:[0-9A-F]{2}){1,6}[0-9A-F]?|0[347A])$")
HEX_PAIRS = re.compile(r"^(?:[0-9A-F]{2})+$")
FRAME_INDEX = re.compile(r"^([0-9A-F]):\s*(.*)$")
LENGTH_LINE = re.compile(r"^[0-9A-F]{3}$")
CAN11_HEADER = re.compile(r"^[0-7][0-9A-F]{2}$")


class ProfileError(Exception):
    pass


# ── reading the log ──

def normalize(line):
    return line.upper().replace(" ", "")


def split_blocks(text):
    """[(command, [reply lines as written])] in log order."""
    blocks = []
    for raw_line in re.split(r"[\r\n]+", text):
        line = TIMESTAMP.sub("", raw_line.strip()).strip()
        if not line:
            continue

        prompted = line.startswith(">")
        line = line.lstrip(">").strip()
        if not line:
            continue

        cmd = normalize(line)
        if prompted or AT_COMMAND.match(cmd) or OBD_COMMAND.match(cmd):
            # echo (ATE1) or the terminal's own copy of what was sent
            if blocks and blocks[-1][0] == cmd and not blocks[-1][1]:
                continue
            blocks.append((cmd, []))
        elif blocks:
            blocks[-1][1].append(line)
    return blocks


def hex_bytes(text):
    """'41 0D 32' or '410D32' -> [0x41, 0x0D, 0x32]; None if not hex."""
    compact = text.upper().replace(" ", "")
    if not HEX_PAIRS.match(compact):
        return None
    return [int(compact[i:i + 2], 16) for i in range(0, len(compact), 2)]


# ── turning reply lines into messages per module ──

class Frames:
    """One command's reply: messages per module id, in arrival order."""

    def __init__(self):
        self.messages = {}   # module id -> [byte lists]
        self.order = []
        self.pending = {}    # module id -> [expected length, bytes so far]

    def add(self, module, data):
        if module not in self.messages:
            self.messages[module] = []
            self.order.append(module)
        self.messages[module].append(data)

    def can_frame(self, module, data):
        """ISO-TP frame with its PCI byte (headers on)."""
        if not data:
            return
        kind = data[0] >> 4
        if kind == 0:
            self.add(module, data[1:1 + (data[0] & 0x0F)])
            return
        if kind == 1 and len(data) >= 2:
            self.pending[module] = [((data[0] & 0x0F) << 8) | data[1], data[2:]]
        elif kind == 2 and module in self.pending:
            self.pending[module][1] += data[1:]
        else:
            return
        total, body = self.pending[module]
        if len(body) >= total:
            del self.pending[module]
            self.add(module, body[:total])


def parse_reply(lines, protocol, headers_on):
    frames = Frames()
    anonymous = 0   # n-th answer without a header = n-th module
    multi = None    # [expected, bytes] for "014", "0: ...", "1: ..."

    for original in lines:
        line = original.upper()
        tokens = line.split()
        compact = line.replace(" ", "")

        if protocol >= 6:
            data = hex_bytes(compact)
            # 29-bit CAN: 18 DA F1 xx, then the PCI byte
            if data and compact.startswith("18DAF1") and len(data) > 4:
                frames.can_frame(("addr", data[3]), data[4:])
                continue
            # 11-bit CAN: 7E8 06 41 00 ... (or 7E8064100... with ATS0)
            if len(tokens) > 1:
                header, rest = tokens[0], " ".join(tokens[1:])
            else:
                header, rest = compact[:3], compact[3:]
            if (CAN11_HEADER.match(header) and hex_bytes(rest)
                    and (len(tokens) > 1 or headers_on)):
                frames.can_frame(("header", header), hex_bytes(rest))
                continue
            # no headers, long reply: length line, then "0: ...", "1: ..."
            if LENGTH_LINE.match(compact):
                multi = [int(compact, 16), []]
                continue
            indexed = FRAME_INDEX.match(line)
            if indexed and multi is not None and hex_bytes(indexed.group(2)):
                multi[1] += hex_bytes(indexed.group(2))
                if len(multi[1]) >= multi[0]:
                    frames.add(("index", anonymous), multi[1][:multi[0]])
                    anonymous += 1
                    multi = None
                continue

        data = hex_bytes(compact)
        if data is None:
            continue  # SEARCHING..., NO DATA, BUS INIT: ...OK and the like
        if protocol <= 5 and headers_on and len(data) > 4:
            # 3 header bytes (source address last), data, check byte
            frames.add(("addr", data[2]), data[3:-1])
        else:
            frames.add(("index", anonymous), data)
            anonymous += 1
    return frames


# ── decoding ──

def decode_dtc(b1, b2):
    return "PCBU"[b1 >> 6] + str((b1 >> 4) & 3) + f"{b1 & 0x0F:X}{b2:02X}"


def read_codes(messages, mode, legacy):
    """Fault codes from answers to 03 (0x43) or 07 (0x47)."""
    codes = []
    for msg in messages:
        if not msg or msg[0] != mode:
            continue
        body = msg[1:] if legacy else msg[2:]   # CAN has a code count first
        for j in range(0, len(body) - 1, 2):
            if (body[j] or body[j + 1]) and decode_dtc(body[j], body[j + 1]) not in codes:
                codes.append(decode_dtc(body[j], body[j + 1]))
    return codes


def ascii_text(data):
    return "".join(chr(b) for b in data if 0x20 < b < 0x7F)


def mode09_data(messages, pid, legacy):
    """Payload of a mode 09 answer with the frames joined."""
    if legacy:
        parts = sorted((m[2], m[3:]) for m in messages if len(m) >= 3 and m[:2] == [0x49, pid])
        return [b for _, chunk in parts for b in chunk]
    for m in messages:
        if len(m) >= 3 and m[:2] == [0x49, pid]:
            return m[3:]
    return []


def round_value(value):
    rounded = round(value, 2)
    return int(rounded) if rounded == int(rounded) else rounded


def first_reply(blocks, commands, pattern):
    for cmd, reply in blocks:
        if cmd in commands:
            for line in reply:
                m = re.search(pattern, line, re.IGNORECASE)
                if m:
                    return m
    return None


def build_profile(text, name, hide_vin=False):
    """Returns (profile dict, [warnings]). Raises ProfileError."""
    blocks = split_blocks(text)
    if not blocks:
        raise ProfileError("no ELM327 commands found in the log")

    warnings = []
    profile = {"name": name}

    version = first_reply(blocks, ("ATZ", "ATI", "ATWS"), r"ELM\S*\s+v?\S+")
    if version:
        profile["elmVersion"] = version.group(0)
    volts = first_reply(blocks, ("ATRV",), r"(\d+(?:\.\d+)?)\s*V")
    if volts:
        profile["voltage"] = float(volts.group(1))

    dpn = first_reply(blocks, ("ATDPN",), r"^\s*A?([0-9A-C])\s*$")
    if dpn:
        protocol = int(dpn.group(1), 16)
    elif any(re.match(r"^7[0-9A-F]{2}\s", l.upper()) for _, r in blocks for l in r):
        protocol = 6
        warnings.append("ATDPN is missing; assumed CAN 11/500 (6). Check with ATDPN in the car.")
    else:
        raise ProfileError("ATDPN is missing from the log, so the protocol is unknown")
    if not 1 <= protocol <= 9:
        raise ProfileError(f"protocol {protocol:X} is not an OBD-II protocol the emulator supports (1–9)")
    profile["protocol"] = protocol
    legacy = protocol <= 5

    # OBD replies, following ATH0 / ATH1
    headers_on = False
    replies = {}   # command -> Frames; an answer with headers wins
    for cmd, reply in blocks:
        if cmd == "ATH1":
            headers_on = True
        elif cmd in ("ATH0", "ATZ", "ATD", "ATWS"):
            headers_on = False
        elif OBD_COMMAND.match(cmd):
            frames = parse_reply(reply, protocol, headers_on)
            if not frames.order:
                continue
            key = cmd[:-1] if len(cmd) % 2 else cmd   # drop the response count digit
            has_headers = any(m[0] != "index" for m in frames.order)
            old = replies.get(key)
            if old is None or has_headers or all(m[0] == "index" for m in old.order):
                replies[key] = frames

    if not replies:
        raise ProfileError("the log has no OBD answers (only AT commands?). Was the ignition on?")

    def is_mask(cmd):
        return len(cmd) == 4 and cmd.startswith("01") and int(cmd[2:], 16) % 0x20 == 0

    # modules: by header if the log has any. Without headers, the number of
    # answers to 0100 / 0120... is the number of modules (other replies can
    # span several lines per module, so they cannot be counted).
    modules = []
    for frames in replies.values():
        for m in frames.order:
            if m[0] != "index" and m not in modules:
                modules.append(m)
    if not modules:
        count = max((len(f.order) for c, f in replies.items() if is_mask(c)), default=1)
        modules = [("index", i) for i in range(count)]
        warnings.append("no ATH1 in the log: modules are numbered 7E8, 7E9... in reply order")
        if count > 1:
            warnings.append("without headers, answers to 03 and 09 are all given to the first module; "
                            "record again with ATH1 to keep them apart")
    modules.sort(key=lambda m: (0, m[1], 0) if m[0] == "header" else (1, "", m[1]))

    def messages_of(cmd, module):
        frames = replies.get(cmd)
        if frames is None:
            return []
        if all(m[0] == "index" for m in frames.order):
            # answer without headers: one line per module only for 0100/0120...;
            # everything else (several lines per module) goes to the first one
            if is_mask(cmd):
                return frames.messages.get(("index", modules.index(module)), [])
            if modules.index(module) == 0:
                return [msg for m in frames.order for msg in frames.messages[m]]
            return []
        return frames.messages.get(module, [])

    # mode 09 data the emulator answers: 02 VIN, 04 calibration, 0A name
    for module in modules:
        for msg in messages_of("0900", module):
            if len(msg) >= 6 and msg[:2] == [0x49, 0x00]:
                mask = int.from_bytes(bytes(msg[2:6]), "big")
                extra = [f"09{p:02X}" for p in range(1, 0x21)
                         if mask & (1 << (0x20 - p)) and p not in (0x02, 0x04, 0x0A, 0x20)]
                if extra:
                    warnings.append("0900 lists " + ", ".join(extra) + ", which the emulator does not answer")
                if mask & (1 << (0x20 - 0x04)) and "0904" not in replies:
                    warnings.append("the car has a calibration ID (0900), but 0904 is not in the log")
                break
        break

    ecus, all_codes, all_pending = [], [], []
    values, raw = {}, {}
    vin = calibration = None
    for i, module in enumerate(modules):
        header = module[1] if module[0] == "header" else f"{0x7E8 + i:X}"

        masks = {}
        for base in range(0, 0xE1, 0x20):
            for msg in messages_of(f"01{base:02X}", module):
                if len(msg) >= 6 and msg[0] == 0x41 and msg[1] == base:
                    masks[f"{base:02X}"] = "".join(f"{b:02X}" for b in msg[2:6])

        name09 = ascii_text(mode09_data(messages_of("090A", module), 0x0A, legacy))
        ecu = {"name": name09[:20] if name09 else KNOWN_MODULES.get(header, f"ECU-{header}"),
               "header": header}
        if module[0] == "addr":
            ecu["address"] = f"{module[1]:02X}"
        if masks:
            ecu["masks"] = masks
        else:
            ecu["pids"] = []
            warnings.append(f"module {header}: no answer to 0100, it will not answer mode 01")

        codes = read_codes(messages_of("03", module), 0x43, legacy)
        pending = read_codes(messages_of("07", module), 0x47, legacy)
        all_codes += [c for c in codes if c not in all_codes]
        all_pending += [c for c in pending if c not in all_pending]

        if vin is None:
            text_vin = ascii_text(mode09_data(messages_of("0902", module), 0x02, legacy))
            vin = text_vin[-17:] or None
        if calibration is None:
            text_cal = ascii_text(mode09_data(messages_of("0904", module), 0x04, legacy))
            calibration = text_cal[:16] or None

        # single-PID answers: start values, or the exact bytes without a formula
        for cmd in replies:
            if not (cmd.startswith("01") and len(cmd) == 4):
                continue
            pid = int(cmd[2:], 16)
            if pid % 0x20 == 0 or pid == 0x01:
                continue
            for msg in messages_of(cmd, module):
                if len(msg) < 3 or msg[0] != 0x41 or msg[1] != pid:
                    continue
                data = msg[2:]
                if pid in FORMULAS:
                    key, scale, offset, size = FORMULAS[pid]
                    if len(data) >= size and not (pid == 0x42 and "voltage" in profile):
                        number = int.from_bytes(bytes(data[:size]), "big")
                        values.setdefault(key, round_value(number * scale + offset))
                else:
                    raw.setdefault(f"{pid:02X}", "".join(f"{b:02X}" for b in data))

        ecu["_mode09"] = any(messages_of(c, module) for c in replies if c.startswith("09"))
        ecu["_codes"] = bool(codes or pending)
        ecus.append(ecu)

    # mode09 / dtcs flags only where they differ from the defaults
    # (first module: yes, the others: no)
    any09 = any(e["_mode09"] for e in ecus)
    anycodes = any(e["_codes"] for e in ecus)
    for i, e in enumerate(ecus):
        if any09 and e["_mode09"] != (i == 0):
            e["mode09"] = e["_mode09"]
        if anycodes and e["_codes"] != (i == 0):
            e["dtcs"] = e["_codes"]
        del e["_mode09"], e["_codes"]

    if vin:
        if len(vin) != 17:
            warnings.append(f'VIN "{vin}" is not 17 characters, check the 0902 answer')
        profile["vin"] = SAMPLE_VIN if hide_vin else vin
    if calibration:
        profile["calibrationId"] = calibration
    if "03" in replies:
        profile["dtcs"] = all_codes
    else:
        warnings.append("no answer to 03 in the log: the profile has no fault codes")
    if all_pending:
        profile["pendingDtcs"] = all_pending
    profile["ecus"] = ecus
    if values:
        profile["values"] = values
    if raw:
        profile["raw"] = raw
    return profile, warnings


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Build an ELM327 Emulator vehicle profile (JSON) from an ELM327 terminal log.")
    parser.add_argument("log", help="terminal log file, or - for stdin")
    parser.add_argument("-o", "--output", help="profile to write (default: print to stdout)")
    parser.add_argument("--name", default="Vehicle from log", help="profile name shown in the emulator")
    parser.add_argument("--hide-vin", action="store_true",
                        help=f"replace the VIN with the sample {SAMPLE_VIN}")
    args = parser.parse_args(argv)

    try:
        if args.log == "-":
            text = sys.stdin.read()
        else:
            with open(args.log, encoding="utf-8", errors="replace") as f:
                text = f.read()
        profile, warnings = build_profile(text, args.name, args.hide_vin)
    except (OSError, ProfileError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1

    out = json.dumps(profile, indent=4, ensure_ascii=False) + "\n"
    if args.output:
        with open(args.output, "w", encoding="utf-8") as f:
            f.write(out)
    else:
        sys.stdout.write(out)

    for w in warnings:
        print(f"warning: {w}", file=sys.stderr)
    modules = ", ".join(f"{e['header']} ({len(e.get('masks', {}))} masks)" for e in profile["ecus"])
    print(f"protocol {profile['protocol']}; modules: {modules}; "
          f"VIN: {profile.get('vin', 'none')}; codes: {len(profile.get('dtcs', []))}"
          f" stored, {len(profile.get('pendingDtcs', []))} pending",
          file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
