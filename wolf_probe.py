"""Read-only inspection of WOLF RPG game directories."""

import argparse
import json
import struct
import sys
from dataclasses import asdict
from pathlib import Path

import lz4.block

from wolf_events import Event, Reader, read_events

# Restrict parsing to the compressed layout observed in the 3.739 sample.
PREFIX = bytes(10) + b"WOLFM\x00\x55\x00\x00\x00\x67\x00\x00\x00\x69"
SIZES = struct.Struct("<II")
DB_PREFIX = bytes.fromhex("00 57 00 00 4f 4c 55 46 4d 00 c4")
MAX_BYTES = 64 * 1024 * 1024


def _unpack(path: Path, prefix: bytes) -> bytes:
    with path.open("rb") as stream:
        if stream.read(len(prefix)) != prefix:
            raise ValueError(f"不支持的文件头 · {path.name}")
        sizes = stream.read(SIZES.size)
        if len(sizes) != SIZES.size:
            raise ValueError("长度字段不完整")
        raw_size, packed_size = SIZES.unpack(sizes)
        if not (0 < raw_size <= MAX_BYTES and 0 < packed_size <= MAX_BYTES):
            raise ValueError("数据大小超出限制")
        packed = stream.read(packed_size + 1)
        if len(packed) != packed_size:
            raise ValueError("压缩长度不符")

    try:
        data = lz4.block.decompress(packed, uncompressed_size=raw_size)
    except lz4.block.LZ4BlockError as exc:
        raise ValueError("解压失败") from exc
    if len(data) != raw_size or len(data) < 4:
        raise ValueError("解压长度不符")
    return data


def map_paths(path: Path) -> list[str]:
    """Read only the first table in the sample's system database."""
    reader = Reader(_unpack(path, DB_PREFIX), 0)
    if not reader.uint() or reader.params(3) != (-2, 0, 8):
        raise ValueError("不支持的系统数据库布局")
    if reader.params(8) != (2000, 1000, 1001, 1002, 1003, 2001, 2002, 2003):
        raise ValueError("地图表字段不匹配")
    paths = []
    for _ in reader.records(reader.uint()):
        reader.take(16)
        paths.append(reader.string())
        for _ in range(3):
            reader.string()
    return paths


def load_map(path: Path) -> tuple[dict[str, int], bytes, int]:
    """Return the header, decompressed bytes and start of the event section."""
    data = _unpack(path, PREFIX)

    # Length includes the NUL terminator. Skip the string and tileset ID.
    text_size = struct.unpack_from("<I", data)[0]
    offset = 4 + text_size + 4
    if not text_size or offset + 16 > len(data) or data[3 + text_size] != 0:
        raise ValueError("地图头不完整")
    width, height, events, layers = struct.unpack_from("<4I", data, offset)
    event_offset = offset + 20 + width * height * layers * 4
    if not width or not height or not layers or event_offset >= len(data):
        raise ValueError("地图尺寸与图块数据不符")
    header = {"width": width, "height": height, "events": events, "layers": layers}
    return header, data, event_offset


def read_map(path: Path) -> dict[str, int]:
    return load_map(path)[0]


def read_map_events(path: Path) -> tuple[dict[str, int], tuple[Event, ...]]:
    header, data, offset = load_map(path)
    return header, read_events(data, offset, header["events"])


def inspect_game(root: Path, *, include_events: bool = False) -> dict:
    if not root.is_dir():
        raise ValueError("请传入游戏根目录")
    archive = root / "Data.wolf"
    data = root / "Data"
    report = {}
    if archive.is_file():
        report["archive"] = {"bytes": archive.stat().st_size, "status": "unparsed"}
    if (data / "BasicData" / "Game.dat").is_file() and (data / "MapData").is_dir():
        maps = {}
        for path in sorted((data / "MapData").iterdir()):
            if path.is_file() and path.suffix.lower() == ".mps":
                try:
                    if include_events:
                        header, events = read_map_events(path)
                        pages = [page for event in events for page in event.pages]
                        maps[path.name] = {
                            **header,
                            "page_count": len(pages),
                            "command_count": sum(len(page.commands) for page in pages),
                            "event_data": [asdict(event) for event in events],
                        }
                    else:
                        maps[path.name] = read_map(path)
                except (OSError, ValueError) as exc:
                    maps[path.name] = {"error": str(exc)}
        report["maps"] = maps
    if not report:
        raise ValueError("未找到 Data.wolf 或包含 BasicData/Game.dat 和 MapData 的 Data 目录")
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="游戏根目录")
    parser.add_argument("--events", action="store_true", help="解析事件页、指令和移动路线")
    args = parser.parse_args()
    try:
        report = inspect_game(args.game, include_events=args.events)
    except (OSError, ValueError) as exc:
        print(exc, file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2, ensure_ascii=False))
    return int(any("error" in entry for entry in report.get("maps", {}).values()))


if __name__ == "__main__":
    sys.exit(main())
