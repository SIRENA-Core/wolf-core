"""Compare the built C++ binaries with the independent Python decoder."""

import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from dataclasses import asdict

import lz4.block

from test_events import sample_event
from wolf_probe import DB_PREFIX, PREFIX, inspect_game
from wolf_title import destination, plain_text, read_title

PROBE = os.environ.get("WOLF_PROBE")
SAMPLE = os.environ.get("WOLF_SAMPLE")
ARCHIVE = os.environ.get("WOLF_ARCHIVE")


def pack(raw, prefix=PREFIX):
    compressed = lz4.block.compress(raw, store_size=False)
    return prefix + struct.pack("<II", len(raw), len(compressed)) + compressed


def json_types(obj):
    return json.loads(json.dumps(obj))


@unittest.skipUnless(PROBE, "设置 WOLF_PROBE 指向已编译的 wolf-probe")
class NativeTest(unittest.TestCase):
    def probe(self, folder, *args, status=0):
        result = subprocess.run([PROBE, folder, *args], capture_output=True, timeout=20)
        self.assertEqual(result.returncode, status, result.stderr)
        return json.loads(result.stdout) if result.stdout else None

    def test_archive_and_invalid_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.probe(root, status=2)
            (root / "Data.wolf").write_bytes(b"test")
            self.assertEqual(self.probe(root), inspect_game(root))

    def test_mixed_maps(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "样本目录"
            maps = root / "Data/MapData"
            maps.mkdir(parents=True)
            basic = root / "Data/BasicData"
            basic.mkdir()
            (basic / "Game.dat").touch()
            header = struct.pack("<I", 1) + b"\0" + struct.pack("<6I", 0, 8, 9, 1, 3, 3)
            raw = header + bytes(8 * 9 * 3 * 4) + sample_event()
            (maps / "地図.MPS").write_bytes(pack(raw))
            expected = json_types(inspect_game(root, include_events=True))
            self.assertEqual(self.probe(root, "--events"), expected)
            broken = {
                "size": pack(raw)[:-1],
                "overflow": pack(raw[:9] + b"\xff" * 16 + raw[25:]),
                "truncated": pack(raw[:-2]),
                "trailing": pack(raw + b"\0"),
                "utf8": pack(raw.replace("你好".encode(), b"\xff" * 6)),
                "budget": pack(raw[:17] + b"\xff" * 4 + raw[21:]),
                "lz4": PREFIX + struct.pack("<II", 100, 1) + b"\xff",
            }
            for name, block in broken.items():
                (maps / f"{name}.mps").write_bytes(block)
            report = self.probe(root, "--events", status=1)["maps"]
            self.assertEqual(report["地図.MPS"], expected["maps"]["地図.MPS"])
            for name in broken:
                self.assertIn("error", report[f"{name}.mps"])

    @unittest.skipUnless(SAMPLE, "设置 WOLF_SAMPLE 后对照官方样例")
    def test_official_maps(self):
        root = Path(SAMPLE)
        self.assertEqual(self.probe(root), inspect_game(root))
        self.assertEqual(self.probe(root, "--events"),
                         json_types(inspect_game(root, include_events=True)))

    @unittest.skipUnless(SAMPLE, "设置 WOLF_SAMPLE 后对照标题分支")
    def test_title_branches(self):
        root = Path(SAMPLE)
        data = root / "Data"
        title = read_title(data)
        expected = {"image": title.image.name, "choices": []}
        for choice in title.choices:
            row = {"label": choice.label, "messages": [], "common_call": None, "quit": False}
            for c in choice.commands:
                if c.opcode == 130:
                    t = destination(data, c)
                    row["target"] = {
                        "name": t.name, "x": t.x, "y": t.y,
                        "tiles": [v for layer in zip(*t.tiles) for v in layer],
                        "events": [asdict(event) for event in t.events],
                    }
                elif c.opcode == 101:
                    row["messages"].append(plain_text(c.texts[0]))
                elif c.opcode == 210:
                    row["common_call"] = c.args
                    break
                elif c.opcode == 175:
                    row["quit"] = True
                    break
            expected["choices"].append(row)
        self.assertEqual(self.probe(root, "--title"), json_types(expected))

    @unittest.skipUnless(SAMPLE, "设置 WOLF_SAMPLE 后验证数据库和公共事件")
    def test_runtime_tables(self):
        report = self.probe(Path(SAMPLE), "--runtime")
        self.assertEqual((report["user_tables"], report["state_tables"]), (18, 20))
        self.assertEqual(report["system_tables"], 28)
        self.assertEqual(report["common_events"], 225)
        self.assertEqual(report["common_commands"], 26865)
        self.assertEqual(sum(report["opcodes"].values()), report["common_commands"])

    @unittest.skipUnless(ARCHIVE, "设置 WOLF_ARCHIVE 后验证 Data.wolf")
    def test_wolf_archive(self):
        report = self.probe(Path(ARCHIVE), "--archive")
        self.assertEqual(report["status"], "ok")
        self.assertEqual(report["archive_version"], 3)
        self.assertEqual(report["mode"], "WOLF RPG 2.10")
        self.assertGreater(report["files"], 0)
        self.assertEqual(report["read_probe"]["path"], "BasicData/Game.dat")
        self.assertTrue(report["read_probe"]["matches_header"])

    @unittest.skipUnless(SAMPLE, "设置 WOLF_SAMPLE 后验证运行时控制流")
    def test_script_execution(self):
        harness = Path(PROBE).with_stem("wolf-vm-test")
        if not harness.is_file():
            self.skipTest("需启用 WOLF_TESTS")
        result = subprocess.run([harness, SAMPLE], capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_runtime_rejects_corrupt_trailer(self):
        with tempfile.TemporaryDirectory() as tmp:
            basic = Path(tmp) / "Data/BasicData"
            basic.mkdir(parents=True)
            for table in ("DataBase", "CDataBase", "SysDatabase"):
                (basic / f"{table}.project").write_bytes(bytes(4))
            (basic / "DataBase.dat").write_bytes(pack(bytes(4) + b"\xc4", DB_PREFIX))
            (basic / "SysDatabase.dat").write_bytes(pack(bytes(4) + b"\xc4", DB_PREFIX))
            (basic / "CDataBase.dat").write_bytes(DB_PREFIX[:-1] + b"\xc2" + bytes(4) + b"\xc2")
            prefix = bytes.fromhex("00 57 00 00 4f 4c 55 46 43 00 93")
            path = basic / "CommonEvent.dat"
            path.write_bytes(pack(bytes(4) + b"\x92", prefix))
            self.assertEqual(self.probe(tmp, "--runtime")["common_events"], 0)
            for raw in (bytes(4), bytes(5), bytes(4) + b"\x92\x00", struct.pack("<I", 0xffffffff)):
                path.write_bytes(pack(raw, prefix))
                self.probe(tmp, "--runtime", status=2)
