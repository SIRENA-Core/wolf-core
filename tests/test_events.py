import os
from pathlib import Path
import struct
import tempfile
import unittest

import lz4.block

from wolf_events import Command, read_events
from wolf_probe import DB_PREFIX, inspect_game, map_paths
from wolf_title import asset, choices, destination, plain_text, read_title


def ints(*values):
    return struct.pack(f"<{len(values)}i", *values)


def string(value):
    raw = value.encode("utf-8") + b"\0"
    return ints(len(raw)) + raw


def sample_event():
    event = b"\x6f" + ints(12345, 7) + string("测试") + ints(4, 8, 1, 0)
    page = b"\x79" + ints(-1) + string("") + bytes(4) + b"\x01" + bytes(36)
    page += bytes(6) + ints(0) + ints(2)
    message = b"\x01" + ints(101) + b"\x00\x01" + string("你好") + b"\x00\x00"
    move = b"\x02" + ints(201, -2) + b"\x01\x00\x01" + bytes(6) + ints(1)
    move += b"\x2f\x01" + ints(2) + b"\x01\x00\x00"
    return event + page + message + move + bytes(7) + b"\x7a\x70\x66"


class EventTest(unittest.TestCase):
    def test_inline_route_and_utf8(self):
        event, = read_events(sample_event(), 0, 1)
        self.assertEqual((event.id, event.name, event.x, event.y), (7, "测试", 4, 8))
        msg, move = event.pages[0].commands
        self.assertEqual(msg.texts, ("你好",))
        self.assertEqual((move.opcode, move.indent, move.args), (201, 1, (-2,)))
        step, = move.route.steps
        self.assertEqual((step.code, step.args), (47, (2,)))

    def test_truncated_at_any_byte(self):
        data = sample_event()
        for i in range(len(data)):
            with self.subTest(offset=i), self.assertRaises(ValueError):
                read_events(data[:i], 0, 1)

    def test_rejects_corruption(self):
        data = sample_event()
        for broken in (data + b"x", data[:-2] + b"\x00\x66", data.replace(b"\x6f", b"\x00")):
            with self.assertRaises(ValueError):
                read_events(broken, 0, 1)
        for count in (0, 2, 0xffffffff):
            with self.assertRaises(ValueError):
                read_events(data, 0, count)

    def test_map_table(self):
        raw = ints(1, -2, 0, 8, 2000, 1000, 1001, 1002, 1003, 2001, 2002, 2003, 2)
        for name in ("MapData/a.mps", "MapData/b.mps"):
            raw += bytes(16) + string(name) + string("") * 3
        packed = lz4.block.compress(raw, store_size=False)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "SysDatabase.dat"
            path.write_bytes(DB_PREFIX + ints(len(raw), len(packed)) + packed)
            self.assertEqual(map_paths(path), ["MapData/a.mps", "MapData/b.mps"])

    def test_paths(self):
        for path in ("../outside.png", "/outside.png", "a.exe", r"..\outside.png"):
            with self.assertRaises(ValueError):
                asset(Path.cwd(), path, ".png")

    def test_nested_branches_and_missing_end(self):
        menu = (
            Command(102, 0, (18,), ("A", "B")),
            Command(401, 0, (2,), ()),
            Command(111, 1, (), ()),
            Command(401, 1, (1,), ()),
            Command(499, 1, (), ()),
            Command(401, 0, (3,), ()),
            Command(175, 1, (), ()),
            Command(499, 0, (), ()),
        )
        a, b = choices(menu, 0)
        self.assertEqual(a.commands, menu[2:5])
        self.assertEqual(b.commands, menu[6:7])
        for bad in (menu[:-1], menu[:5] + menu[1:2] + menu[6:], menu[:5] + menu[-1:]):
            with self.assertRaises(ValueError):
                choices(bad, 0)

    def test_dialogue(self):
        self.assertEqual(plain_text(r"\f[10]test"), "test")
        self.assertEqual(plain_text(r"\c[1]\r[文字,读音]\c[0]"), "文字")


@unittest.skipUnless(os.environ.get("WOLF_SAMPLE"), "设置 WOLF_SAMPLE 后测试官方 3.739 样例")
class OfficialSampleTest(unittest.TestCase):
    def setUp(self):
        self.root = Path(os.environ["WOLF_SAMPLE"])

    def test_four_maps(self):
        report = inspect_game(self.root, include_events=True)["maps"]
        self.assertEqual(
            {name: (m["events"], m["page_count"], m["command_count"]) for name, m in report.items()},
            {"TitleMap.mps": (1, 1, 89), "SampleMapA.mps": (25, 26, 685),
             "SampleMapB.mps": (6, 6, 36), "Dungeon.mps": (5, 6, 79)},
        )

    def test_title(self):
        data = self.root / "Data"
        title = read_title(data)
        self.assertTrue(title.image.is_file())
        start, resume, quit_game = title.choices
        transfer, = (c for c in start.commands if c.opcode == 130)
        target = destination(data, transfer)
        self.assertEqual((target.name, target.x, target.y), ("SampleMapA.mps", 15, 21))
        self.assertEqual((len(target.tiles), len(target.events)), (1200, 25))
        self.assertEqual(sum(c.opcode == 101 for c in start.commands), 5)
        self.assertTrue(any(c.opcode == 210 and c.args[0] == 500014 for c in resume.commands))
        self.assertTrue(any(c.opcode == 175 for c in quit_game.commands))
