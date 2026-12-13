"""Static branch inspection for the sample title event, without running scripts."""

from dataclasses import dataclass
from pathlib import Path
import re
import struct

from wolf_events import Command, Event, read_events
from wolf_probe import load_map, map_paths, read_map_events


@dataclass(frozen=True)
class Choice:
    label: str
    commands: tuple[Command, ...]


@dataclass(frozen=True)
class Title:
    image: Path
    choices: tuple[Choice, ...]


@dataclass(frozen=True)
class Destination:
    name: str
    width: int
    height: int
    x: int
    y: int
    tiles: list[tuple[int, ...]]
    events: tuple[Event, ...]


def asset(data: Path, name: str, suffix: str) -> Path:
    # Do not follow script-provided absolute paths or links outside Data.
    relative = Path(name.replace("\\", "/"))
    if relative.anchor or ".." in relative.parts or relative.suffix.lower() != suffix:
        raise ValueError("非法的资源路径")
    path = (data / relative).resolve()
    if not path.is_relative_to(data.resolve()):
        raise ValueError("资源路径越界")
    return path


def choices(commands: tuple[Command, ...], index: int) -> tuple[Choice, ...]:
    menu = commands[index]
    labels = menu.texts
    if not labels or not menu.args or menu.args[0] & 15 != len(labels):
        raise ValueError("选项数与字符串数不一致")
    branches = {}
    start = None
    key = None
    for pos in range(index + 1, len(commands)):
        c = commands[pos]
        if c.indent > menu.indent:
            continue
        if c.indent < menu.indent or c.opcode not in (401, 499):
            break
        if start is not None:
            branches[key] = commands[start:pos]
        if c.opcode == 499:
            # Sample choice labels use IDs 2..N+1. ID 1 can occur in nested conditions.
            if set(branches) != set(range(2, 2 + len(labels))):
                raise ValueError("选项分支不匹配")
            return tuple(Choice(s.strip(), branches[i]) for i, s in enumerate(labels, 2))
        if len(c.args) != 1 or c.args[0] in branches:
            raise ValueError("选项分支编号无效")
        start, key = pos + 1, c.args[0]
    raise ValueError("选项缺少结束指令")


def read_title(data: Path) -> Title:
    _, events = read_map_events(data / "MapData/TitleMap.mps")
    for event in events:
        for page in event.pages:
            picture = None
            for index, c in enumerate(page.commands):
                if c.indent:
                    continue
                if c.opcode == 150 and c.args[:1] == (0,) and c.texts:
                    picture = c.texts[0]
                if c.opcode == 102 and picture:
                    return Title(asset(data, picture, ".png"), choices(page.commands, index))
    raise ValueError("未找到可预览的标题图片和菜单")


def destination(data: Path, transfer: Command) -> Destination:
    if len(transfer.args) < 4 or transfer.args[0] != -1:
        raise ValueError("暂不支持这种转移方式")
    x, y, map_id = transfer.args[1:4]
    paths = map_paths(data / "BasicData/SysDatabase.dat")
    if not 0 <= map_id < len(paths):
        raise ValueError("找不到目标地图编号")
    path = asset(data, paths[map_id], ".mps")
    header, raw, offset = load_map(path)
    width, height = header["width"], header["height"]
    if not (0 <= x < width and 0 <= y < height):
        raise ValueError("地图落点越界")
    cells = width * height
    layers = header["layers"]
    if cells > 10_000 or layers > 16:
        raise ValueError("地图超出预览尺寸限制")
    # Layer-major tile IDs in column order. Each (x, y) uses x * height + y.
    start = offset - 4 * cells * layers
    planes = struct.iter_unpack(f"<{cells}I", raw[start:offset])
    tiles = list(zip(*planes))
    events = read_events(raw, offset, header["events"])
    return Destination(path.name, width, height, x, y, tiles, events)


def plain_text(text: str) -> str:
    text = re.sub(r"\\r\[([^,\]]+),[^\]]*\]", r"\1", text)
    return re.sub(r"\\[cf]\[\d+\]", "", text)
