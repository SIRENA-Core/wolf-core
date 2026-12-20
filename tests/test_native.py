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
LIEAT = os.environ.get("WOLF_LIEAT")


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

    def test_archive_header_diagnostics(self):
        with tempfile.TemporaryDirectory() as tmp:
            archive = Path(tmp) / "Data.wolf"
            for header, message in [
                (b"DX\x09\x00" + bytes(60), b"unsupported DX archive version 9"),
                (b"DX\x08\x00" + bytes(60), b"DX v8 archive size out of supported range"),
                (bytes(23), b"too small"),
                *((bytes(n), b"unsupported or incorrectly keyed") for n in range(24, 28)),
            ]:
                with self.subTest(size=len(header)):
                    archive.write_bytes(header)
                    result = subprocess.run([PROBE, archive, "--archive"],
                                            capture_output=True, timeout=5)
                    self.assertEqual(result.returncode, 2)
                    self.assertIn(message, result.stderr)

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

    @unittest.skipUnless(LIEAT and os.name == "nt", "设置 WOLF_LIEAT 后验证英文 1.06")
    def test_parallel_picture_menu(self):
        archive = Path(LIEAT)
        title = self.probe(archive, "--startup")
        self.assertEqual(title["resolution"], [320, 240])
        self.assertEqual(title["choice_position"], [-1000, -1000])
        self.assertEqual(title["window_art"]["pause"], {"file": "SystemFile/Text_P.png", "frames": 6})
        self.assertEqual(len(title["choices"]), 3)
        self.assertEqual(title["deferred"], [])
        self.assertTrue(title["audio"][0]["file"].endswith(".mp3"))
        result = self.probe(archive, "--choice=0,210")
        self.assertEqual(result["unsupported"], 0)
        self.assertEqual(title["parallel_issues"], [])
        self.assertEqual(result["parallel_issues"], [])
        menu, intro = result["frames"]
        self.assertEqual(menu["ids"], [1, 3, 4, 5])
        self.assertEqual((intro["map"], intro["player_half"]), (4, [18, 12]))
        self.assertTrue(intro["message"])
        self.assertEqual(intro["ids"], [10, 15, 50, 51])
        self.assertTrue(self.probe(archive, "--choice=2,15")["quit"])

    @unittest.skipUnless(ARCHIVE, "设置 WOLF_ARCHIVE 后验证 Data.wolf")
    def test_wolf_archive(self):
        report = self.probe(Path(ARCHIVE), "--archive")
        self.assertEqual(report["status"], "ok")
        self.assertEqual(report["archive_version"], 3)
        self.assertEqual(report["mode"], "WOLF RPG 2.10")
        self.assertGreater(report["files"], 0)
        self.assertEqual(report["read_probe"]["path"], "BasicData/Game.dat")
        self.assertTrue(report["read_probe"]["matches_header"])

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "Windows 旧版封包启动回归需要 WOLF_ARCHIVE")
    def test_legacy_startup(self):
        report = self.probe(Path(ARCHIVE), "--startup")
        self.assertEqual((report["common_events"], report["common_commands"]), (91, 4846))
        self.assertEqual(report["position"], [4, 1])
        self.assertEqual(report["resolution"], [640, 480])
        self.assertEqual(report["audio"][0]["frame"], 30)
        self.assertEqual(report["audio"][0]["pitch"], 80)
        self.assertEqual(report["selection"], 1)
        self.assertEqual(report["choice_position"], [310, 360])
        self.assertEqual(report["window_art"]["pause"]["file"], "")
        self.assertEqual(report["window_art"]["cursor"], {"file": "SystemFile/CursorBase.png", "frames": 1})
        self.assertEqual(report["window_art"]["frame"]["file"], "SystemFile/WindowBase.png")
        for issue in report["parallel_issues"]:
            self.assertNotIn(issue["common"], (13, 22, 25, 26, 37, 38, 43, 47))
            self.assertNotEqual(issue["opcode"], 123)
        self.assertNotIn(221, report["deferred"])
        self.assertNotIn(140, report["deferred"])
        self.assertEqual(report["choices"][2]["rgb"], 0x646464)

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_title_continuation(self):
        result = self.probe(Path(ARCHIVE), "--choice=0,20,199,200,250,300,650,700,900,1100,1450,8100")
        frames = {item["frame"]: item for item in result["frames"]}
        self.assertEqual(result["unsupported"], 0, result.get("issue"))
        self.assertEqual(frames[0]["ids"], [-1])
        self.assertEqual(frames[20]["ids"], [])
        self.assertEqual(frames[199]["ids"], [])
        self.assertEqual(frames[200]["ids"], [1])
        self.assertEqual(frames[250]["alpha"], [127])
        self.assertEqual(frames[300]["alpha"], [255])
        self.assertEqual(frames[650]["alpha"], [127])
        self.assertEqual(frames[700]["ids"], [])
        self.assertEqual(frames[900]["ids"], [20])
        self.assertTrue(frames[900]["key_wait"])
        self.assertEqual(frames[1100]["ids"], [20, 30])
        self.assertEqual(frames[1450]["ids"], [20])
        self.assertEqual(frames[8100]["ids"], [20])
        self.assertEqual(result["sounds"], [[0, 2, False, 0], [0, 0, True, 50], [900, 2, False, 0]])

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_opening_confirm(self):
        result = self.probe(Path(ARCHIVE), "--choice=0,900,1100,1150:10")
        self.assertTrue(result["frames"][-2]["key_wait"])
        self.assertEqual(result["frames"][-1]["ids"], [])
        self.assertEqual(result["sounds"][-1], [1150, 2, True, 0])
        dest = result["destination"]
        self.assertEqual((dest["id"], dest["x"], dest["y"]), (1, 13, 7))
        self.assertEqual((dest["size"], dest["tileset"], dest["events"]), ([25, 15], 1, 15))
        self.assertEqual(result["unsupported"], 0, result.get("issue"))
        self.assertTrue(result["frames"][-1]["waiting"])
        self.assertEqual(result["frames"][-1]["event"], 0)
        self.assertEqual(dest.get("tiles_checked"), 1125, dest)
        self.assertEqual((dest["tile_size"], dest["slots"]), (32, 16))

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_entry_map_autorun(self):
        result = self.probe(Path(ARCHIVE), "--choice=0,1150:10,1249,1250,1275,1300,1450")
        frames = {row["frame"]: row for row in result["frames"]}
        self.assertEqual(frames[1249]["ids"], [])
        self.assertEqual(frames[1250]["ids"], [39605, 39606, 90000, 90001])
        self.assertEqual(frames[1275]["alpha"], [50, 50, 255, 127])
        self.assertEqual(frames[1300]["alpha"], [50, 50, 255, 255])
        self.assertIn(1450, frames)
        self.assertEqual(result["unsupported"], 0, result.get("issue"))

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_opening_route(self):
        result = self.probe(Path(ARCHIVE), "--choice=0,1150:10,1500,1550,1700")
        self.assertEqual(result["unsupported"], 0, result.get("issue"))
        self.assertTrue(result["frames"][-1]["message"])
        self.assertEqual(result["frames"][-1]["player_half"], [26, 13])
        self.assertNotIn(90001, result["frames"][-1]["ids"])

    @unittest.skipUnless(SAMPLE, "需要官方样例")
    def test_sample_route(self):
        report = self.probe(Path(SAMPLE), "--choice=0,2,20,50,60:10,70:10,80:10,90:10,120,130:10")
        self.assertEqual(report["unsupported"], 0, report.get("issue"))
        frames = {f["frame"]: f for f in report["frames"]}
        self.assertEqual((frames[0]["direction"], frames[2]["direction"]), (4, 8))
        self.assertGreater(frames[20]["jump"], 0)
        self.assertEqual(frames[50]["jump"], 0)
        for frame in (50, 60, 70, 80, 120):
            self.assertTrue(frames[frame]["message"])
            self.assertEqual(frames[frame]["text_origin"], [20, 172, 12])
            self.assertEqual(frames[frame]["pause_offset"], [160, 60])
        self.assertFalse(frames[130]["message"])
        self.assertNotIn("pause_offset", frames[130])
        self.assertTrue(frames[130]["has_hero"])
        self.assertNotIn(63, [i["common"] for i in report["parallel_issues"]])
        self.assertTrue(frames[60].get("windows"))
        self.assertEqual(frames[130]["player_opacity"], 255)

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_opening_dialogue(self):
        report = self.probe(Path(ARCHIVE), "--choice=0,1150:10,1700,1710:10,1760,1810,2050")
        self.assertEqual(report["unsupported"], 0, report.get("issue"))
        frames = {f["frame"]: f for f in report["frames"]}
        self.assertTrue(frames[1700]["centered"])
        self.assertEqual(frames[1700]["face"], 0)
        # The title script has already set black with 151 [0, 0]. A transfer
        # must not flash a normal-brightness frame before the map fades in.
        self.assertEqual(frames[1700]["tone"], [0, 0, 0])
        self.assertEqual(frames[1760]["tone"], [25, 25, 40])
        self.assertEqual(frames[1810]["tone"], [50, 50, 80])
        self.assertNotIn(90000, frames[1810]["ids"])
        self.assertTrue(frames[2050]["message"])

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_concurrent_routes(self):
        report = self.probe(Path(ARCHIVE), "--choice=0,1150:10,1710:10,2060:10,2065,2070,2100")
        self.assertEqual(report["unsupported"], 0, report.get("issue"))
        frames = {f["frame"]: f for f in report["frames"]}
        self.assertEqual(frames[2060]["actors"]["2"]["direction"], 6)
        self.assertEqual(frames[2065]["actors"]["2"]["direction"], 8)
        self.assertTrue(frames[2070]["waiting"])
        self.assertEqual(frames[2100]["player_half"], [24, 14])
        self.assertIn(99000, frames[2100]["ids"])
        self.assertEqual(frames[2100]["text_origin"], [10, 432, 20])
        self.assertEqual(report["parallel_issues"], [])
        self.assertEqual(frames[2100]["direction"], 6)
        self.assertEqual(frames[2100]["actors"]["0"]["half"], [26, 14])
        self.assertEqual(frames[2100]["actors"]["0"]["direction"], 4)
        self.assertTrue(frames[2100]["message"])
        self.assertEqual(frames[2100]["face"], 35)
        self.assertTrue(any(2060 < s[0] <= 2100 and s[1] == 2 for s in report["sounds"]))

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_scripted_load_cursor_and_cancel(self):
        result = self.probe(Path(ARCHIVE), "--choice=1,15,20:2,25,30:8,35,40:10,45,50:11")
        self.assertEqual(result["unsupported"], 0, result.get("issue"))
        frames = {f["frame"]: f for f in result["frames"]}
        self.assertEqual(frames[0]["windows"]["70001"], [200, 60, 250, 385])
        for tick, y in ((15, 70), (25, 145), (35, 70), (45, 70)):
            self.assertTrue(frames[tick]["key_wait"])
            self.assertEqual(frames[tick]["windows"]["70002"], [208, y, 235, 60])
            self.assertEqual(frames[tick]["loaded"], 0)
        self.assertFalse(frames[50]["talking"])
        self.assertNotIn(70002, frames[50]["ids"])

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包")
    def test_opening_to_free_movement(self):
        # Confirm inputs are ignored while a timed wait or route runs.
        request = "--choice=0,1150:10,1710:10,2060:10,2065,2070,2100,2130:10"
        request += "".join(f",{frame}:10" for frame in range(2230, 8200, 51))
        result = self.probe(Path(ARCHIVE), request)
        self.assertEqual(result["unsupported"], 0, result.get("issue"))
        frames = result["frames"]
        self.assertEqual(sorted({f["map"] for f in frames[1:]}), [1, 2, 3])
        self.assertTrue(any(f["map"] == 2 and f["message"] for f in frames))
        self.assertTrue(any(f["map"] == 3 and f["player_opacity"] == 0 for f in frames))
        end = frames[-1]
        self.assertFalse(end["talking"] or end["waiting"] or result["quit"])
        self.assertEqual((end["map"], end["player_half"]), (3, [20, 12]))
        self.assertEqual((end["player_opacity"], end["saved"]), (255, 1))
        self.assertEqual(result["parallel_issues"], [])
        self.assertFalse(any(500 in f["ids"] for f in frames if f["map"] in (1, 2)))
        self.assertEqual(end["ids"], [500, 600, 601])

    @unittest.skipUnless(ARCHIVE and os.name == "nt", "需要旧版封包和 SDL")
    def test_sdl_investigation_round_trip(self):
        preview = Path(PROBE).with_stem("wolf-preview")
        if not preview.is_file():
            self.skipTest("需启用 WOLF_PREVIEW")
        # Each key or idle period consumes one host walking interval.
        investigation = "248Z"
        memory = investigation + "Z..........Z" + "." * 75
        returned = memory + "ZZ..........Z..........ZZ" + "." * 70 + "6"
        for keys, expected in (
            (investigation, b"Map 3 player 9,7 key wait 1 message 0 layers 500 600 601 99100 99101"),
            (memory, b"Map 86 player 10,9 key wait 0 message 1"),
            (returned, b"Map 3 player 10,7 key wait 0 message 0 layers 500 600 601"),
        ):
            with self.subTest(keys=keys):
                result = subprocess.run([preview, ARCHIVE, f"--choice-test=0,play={keys}"],
                                        capture_output=True, timeout=60)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(expected, result.stdout)

    @unittest.skipUnless(SAMPLE, "需要官方样例")
    def test_sample_quit(self):
        report = self.probe(Path(SAMPLE), "--choice=2")
        self.assertEqual(report["unsupported"], 0)
        self.assertTrue(report["quit"])
        self.assertFalse(report["frames"][-1]["talking"])

    @unittest.skipUnless(SAMPLE, "需要官方样例")
    def test_sample_tiles(self):
        dest = self.probe(Path(SAMPLE), "--choice=0")["destination"]
        self.assertEqual(dest["tiles_checked"], 3600)
        self.assertEqual((dest["tile_size"], dest["slots"]), (16, 32))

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
            legacy_prefix = bytes.fromhex("00 57 00 00 4f 4c 00 46 43 00 8f")
            path.write_bytes(legacy_prefix + bytes(4) + b"\x8f")
            self.assertEqual(self.probe(tmp, "--runtime")["common_events"], 0)
            for raw in (bytes(4), bytes(4) + b"\x92", bytes(4) + b"\x8f\x00", bytes(3)):
                path.write_bytes(legacy_prefix + raw)
                self.probe(tmp, "--runtime", status=2)
