import struct
import tempfile
import unittest
from pathlib import Path

import lz4.block

from wolf_probe import MAX_BYTES, PREFIX, inspect_game, read_map


def make_map() -> bytes:
    # Synthetic 2 x 1 map with three layers, no game assets.
    raw = struct.pack("<I", 1) + b"\0" + struct.pack("<6I", 0, 2, 1, 0, 3, 3)
    raw += bytes(2 * 1 * 3 * 4) + b"\x66"
    packed = lz4.block.compress(raw, store_size=False)
    return PREFIX + struct.pack("<II", len(raw), len(packed)) + packed


class ProbeTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name) / "测试游戏"
        self.root.mkdir()

    def test_unrelated_game(self):
        (self.root / "Game.exe").touch()
        with self.assertRaises(ValueError):
            inspect_game(self.root)

    def test_archive_only(self):
        (self.root / "Data.wolf").write_bytes(b"abc")
        self.assertEqual(inspect_game(self.root), {"archive": {"bytes": 3, "status": "unparsed"}})

    def test_one_bad_map_does_not_hide_good_maps(self):
        basic = self.root / "Data" / "BasicData"
        basic.mkdir(parents=True)
        (basic / "Game.dat").touch()
        maps = self.root / "Data" / "MapData"
        maps.mkdir()
        (maps / "a.mps").write_bytes(b"unknown")
        (maps / "b.MPS").write_bytes(make_map())
        result = inspect_game(self.root)["maps"]
        self.assertIn("error", result["a.mps"])
        self.assertEqual(result["b.MPS"], {"width": 2, "height": 1, "events": 0, "layers": 3})

    def test_invalid_lengths_and_compression(self):
        path = self.root / "test.mps"
        for name, data in {
            "short header": PREFIX,
            "too big": PREFIX + struct.pack("<II", MAX_BYTES + 1, 1) + b"x",
            "truncated": make_map()[:-1],
            "extra data": make_map() + b"x",
            "bad lz4": PREFIX + struct.pack("<II", 20, 1) + b"\xff",
        }.items():
            with self.subTest(name=name):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    read_map(path)
