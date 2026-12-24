import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).resolve().parents[1] / "gmp_inspect.py"
spec = importlib.util.spec_from_file_location("gmp_inspect", TOOL)
gmp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gmp)


def chunk(tag, payload):
    return tag + struct.pack("<I", len(payload)) + payload


def dmap(base=0, height=1, offset=0, block=0):
    return (struct.pack("<I", base) * 65536 + struct.pack("<I", 2)
            + struct.pack("<II", height | offset << 8, block)
            + struct.pack("<I", 1) + bytes(12))


def map_file(*chunks, version=500):
    return b"GBMP" + struct.pack("<H", version) + b"".join(chunks)


class GmpTests(unittest.TestCase):
    def assertInvalid(self, data, message):
        report = gmp.inspect(data)
        self.assertFalse(report["valid"])
        self.assertTrue(any(message in i["message"] for i in report["issues"]), report["issues"])

    def test_valid(self):
        data = map_file(chunk(b"DMAP", dmap()), chunk(b"ZONE", bytes([16, 1, 2, 3, 4, 1]) + b"x"),
                        chunk(b"MOBJ", bytes(6)), chunk(b"LGHT", bytes(16)),
                        chunk(b"ANIM", bytes([0, 0, 1, 0, 1, 0, 2, 0])),
                        chunk(b"RGEN", bytes(gmp.RGEN_BYTES)), chunk(b"EDIT", b"opaque"))
        report = gmp.inspect(data)
        self.assertTrue(report["valid"], report["issues"])
        self.assertEqual(report["stats"]["dmap"]["referenced_columns"], 1)
        self.assertEqual(report["stats"]["zones"][16], 1)
        self.assertEqual(report["stats"]["animations"], 1)

    def test_headers(self):
        for data, message in [(b"", "GBMP"), (map_file(version=499), "Unsupported version"),
                              (map_file(b"abc"), "Truncated chunk header"),
                              (map_file(b"DMAP" + struct.pack("<I", 100)), "past end"),
                              (map_file(), "DMAP chunk missing")]:
            with self.subTest(message=message):
                self.assertInvalid(data, message)

    def test_dmap(self):
        for payload, message in [(b"", "Truncated DMAP"), (dmap(base=2), "base index"),
                                 (dmap(height=0, offset=1), "height or span"),
                                 (dmap(height=3), "height or span"),
                                 (dmap(block=1), "Block index"),
                                 (dmap() + b"x", "Block data size"),
                                 (bytes(262144) + struct.pack("<I", 0xffffffff) + bytes(4), "Column data")]:
            with self.subTest(message=message):
                self.assertInvalid(map_file(chunk(b"DMAP", payload)), message)
        self.assertInvalid(map_file(chunk(b"DMAP", dmap()), chunk(b"DMAP", dmap())), "Duplicate")

    def test_records(self):
        for tag, payload, message in [
            (b"ZONE", b"x", "zone header"),
            (b"ZONE", bytes([1, 0, 0, 1, 1, 3]), "Zone name"),
            (b"ZONE", bytes([1, 255, 0, 2, 1, 0]), "rectangle"),
            (b"MOBJ", b"x", "divisible"), (b"LGHT", b"x", "divisible"),
            (b"ANIM", bytes([0, 0, 0, 0, 1, 0]), "Animation frames"),
            (b"RGEN", bytes(2), "RGEN must")]:
            with self.subTest(tag=tag, message=message):
                self.assertInvalid(map_file(chunk(b"DMAP", dmap()), chunk(tag, payload)), message)

    def test_unknown_is_reported(self):
        report = gmp.inspect(map_file(chunk(b"DMAP", dmap()), chunk(b"ABCD", b"abc")))
        self.assertTrue(report["valid"])
        self.assertTrue(any("Unknown chunk" in i["message"] for i in report["issues"]))

    def test_bundle_and_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root / "data"
            data.mkdir()
            (data / "test.gmp").write_bytes(map_file(chunk(b"DMAP", dmap())))
            (data / "test.sty").write_bytes(b"GBST" + struct.pack("<H", 700))
            (data / "test.scr").write_bytes(bytes(77538))
            names = ("test.gmp", "test.sty", "test.scr")
            self.assertEqual(gmp.check_bundle(root, names), [])
            self.assertTrue(gmp.check_bundle(root, ("../test.gmp", *names[1:])))
            (data / "test.sty").write_bytes(b"bad")
            self.assertTrue(gmp.check_bundle(root, names))
            run = subprocess.run([sys.executable, str(TOOL), "validate", "--json", str(data / "test.gmp")],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 0)
            self.assertTrue(json.loads(run.stdout)[0]["valid"])
            run = subprocess.run([sys.executable, str(TOOL), "validate", str(data / "missing.gmp")],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 1)


if __name__ == "__main__":
    unittest.main()
