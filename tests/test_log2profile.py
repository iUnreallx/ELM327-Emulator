"""Tests for tools/log2profile.py.

tests/data/*.log were produced by the emulator itself from the matching
*.profile.json (Step 3 command list of profiles/README.md), in different log
styles: headers on/off, spaces off, echo, timestamps, CAN 11/29-bit, ISO 9141,
KWP. The script must recover the same car from each log.

Run: python3 tests/test_log2profile.py   (or ctest)
"""

import json
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))

import log2profile  # noqa: E402

DATA = os.path.join(HERE, "data")
KEYS = {key: pid for pid, (key, *_rest) in log2profile.FORMULAS.items()}


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def supported_pids(ecu):
    """Mode 01 PIDs an ECU answers, as the emulator sees them (incl. 00/20/40...)."""
    pids = set()
    for p in ecu.get("pids", []):
        pids.add(KEYS[p] if p in KEYS else int(p, 16))
    for base, mask in ecu.get("masks", {}).items():
        base = int(base, 16)
        pids.add(base)
        bits = int(mask, 16)
        pids.update(base + 1 + i for i in range(32) if bits & (1 << (31 - i)))
    pids.add(0)
    for p in list(pids):
        pids.update(range(0x20, p, 0x20))
    return pids


def convert(name):
    text = read(os.path.join(DATA, name + ".log"))
    return log2profile.build_profile(text, "test")


class FromEmulatorLogs(unittest.TestCase):
    def check_same_car(self, name, check_mode09=True):
        source = json.loads(read(os.path.join(DATA, name + ".profile.json")))
        profile, warnings = convert(name)

        self.assertEqual(profile["protocol"], source["protocol"])
        self.assertEqual(profile.get("vin"), source.get("vin"))
        self.assertEqual(profile.get("calibrationId"), source.get("calibrationId"))
        self.assertEqual(profile.get("dtcs", []), source.get("dtcs", []))
        self.assertEqual(profile.get("pendingDtcs", []), source.get("pendingDtcs", []))
        self.assertEqual(len(profile["ecus"]), len(source["ecus"]))

        for i, (got, want) in enumerate(zip(profile["ecus"], source["ecus"])):
            with self.subTest(ecu=i):
                self.assertEqual(supported_pids(got), supported_pids(want))
                if "address" in want:
                    self.assertEqual(got.get("address"), want["address"])
                if check_mode09:
                    self.assertEqual(got.get("mode09", i == 0), want.get("mode09", i == 0))
        return profile, warnings

    def test_can29_timestamps_echo_spaces_off(self):
        profile, _ = self.check_same_car("can29")
        self.assertEqual([e["name"] for e in profile["ecus"]], ["ECM", "TCM"])

    def test_iso9141_two_modules(self):
        profile, _ = self.check_same_car("iso9141")
        self.assertEqual(profile["values"]["rpm"], 900)

    def test_kwp_without_headers(self):
        _, warnings = self.check_same_car("kwp-no-headers")
        self.assertTrue(any("ATH1" in w for w in warnings))

    def test_without_headers_mode09_goes_to_first_module(self):
        # Known limit: without ATH1 the second module's mode 09 answers
        # cannot be told apart. Everything else must still match.
        profile, warnings = self.check_same_car("petrol-no-headers", check_mode09=False)
        self.assertTrue(any("first module" in w for w in warnings))
        self.assertEqual(profile["values"]["rpm"], 820)
        self.assertEqual(profile["values"]["coolant"], 88)


class ReadmeWalkthrough(unittest.TestCase):
    def test_readme_log_gives_the_example_profile(self):
        readme = read(os.path.join(ROOT, "profiles", "README.md"))
        log = re.search(r"```\n(>ATZ\n.*?)```", readme, re.S).group(1)
        profile, _ = log2profile.build_profile(log, "Example: built from a car log")
        expected = json.loads(read(os.path.join(ROOT, "profiles", "example-from-car-log.json")))
        self.assertEqual(profile, expected)


class LogFormats(unittest.TestCase):
    def test_prompt_on_its_own_line_and_crlf(self):
        log = "ATZ\r\nELM327 v2.1\r\n>\r\nATDPN\r\nA6\r\n>\r\nATH1\r\nOK\r\n>\r\n0100\r\n7E8 06 41 00 80 18 00 00\r\n>\r\n03\r\n7E8 02 43 00\r\n"
        profile, _ = log2profile.build_profile(log, "x")
        self.assertEqual(profile["elmVersion"], "ELM327 v2.1")
        self.assertEqual(profile["ecus"][0]["masks"], {"00": "80180000"})
        self.assertEqual(profile["dtcs"], [])

    def test_multiframe_length_line_is_not_a_command(self):
        log = ">ATDPN\nA6\n>0902\n014\n0: 49 02 01 31 48 47\n1: 42 48 34 31 4A 58 4D\n2: 4E 31 30 39 31 38 36\n>0100\n41 00 80 00 00 00\n"
        profile, _ = log2profile.build_profile(log, "x")
        self.assertEqual(profile["vin"], "1HGBH41JXMN109186")

    def test_values_and_raw_bytes(self):
        log = (">ATDPN\nA6\n>ATH1\nOK\n>0100\n7E8 06 41 00 30 18 00 00\n"
               ">010C1\n7E8 04 41 0C 0C 80\n>0103\n7E8 04 41 03 02 00\n")
        profile, _ = log2profile.build_profile(log, "x")
        self.assertEqual(profile["values"], {"rpm": 800})
        self.assertEqual(profile["raw"], {"03": "0200"})

    def test_dtc_prefixes(self):
        log = ">ATDPN\nA6\n>0100\n41 00 80 00 00 00\n>03\n43 04 01 33 52 34 80 01 C1 00\n"
        profile, _ = log2profile.build_profile(log, "x")
        self.assertEqual(profile["dtcs"], ["P0133", "C1234", "B0001", "U0100"])

    def test_pending_codes(self):
        log = (">ATDPN\nA6\n>ATH1\nOK\n>0100\n7E8 06 41 00 80 00 00 00\n7E9 06 41 00 80 00 00 00\n"
               ">03\n7E8 02 43 00\n7E9 02 43 00\n>07\n7E8 02 47 00\n7E9 04 47 01 07 00\n")
        profile, _ = log2profile.build_profile(log, "x")
        self.assertEqual(profile["dtcs"], [])
        self.assertEqual(profile["pendingDtcs"], ["P0700"])
        self.assertEqual([e.get("dtcs") for e in profile["ecus"]], [False, True])

    def test_hide_vin(self):
        log = ">ATDPN\nA6\n>0100\n41 00 80 00 00 00\n>0902\n014\n0: 49 02 01 57 56 57\n1: 5A 5A 5A 31 4A 5A 33\n2: 57 30 33 38 36 37 35\n"
        profile, _ = log2profile.build_profile(log, "x", hide_vin=True)
        self.assertEqual(profile["vin"], log2profile.SAMPLE_VIN)

    def test_errors(self):
        with self.assertRaises(log2profile.ProfileError):
            log2profile.build_profile("hello\nworld\n", "x")
        with self.assertRaises(log2profile.ProfileError):
            log2profile.build_profile(">ATZ\nELM327 v1.5\n>ATDPN\nA6\n>0100\nUNABLE TO CONNECT\n", "x")
        with self.assertRaises(log2profile.ProfileError):
            log2profile.build_profile(">0100\n41 00 80 00 00 00\n", "x")   # no ATDPN, no headers


if __name__ == "__main__":
    unittest.main()
