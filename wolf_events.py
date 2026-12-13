"""Decode the event section of the compressed WOLF 3.739 sample maps."""

from dataclasses import dataclass
import struct


@dataclass(frozen=True, slots=True)
class Step:
    code: int
    args: tuple[int, ...]


@dataclass(frozen=True, slots=True)
class Route:
    settings: tuple[int, ...]
    steps: tuple[Step, ...]


@dataclass(frozen=True, slots=True)
class Command:
    opcode: int
    indent: int
    args: tuple[int, ...]
    texts: tuple[str, ...]
    route: Route | None = None


@dataclass(frozen=True, slots=True)
class Page:
    graphic: str
    trigger: int
    route: Route
    commands: tuple[Command, ...]


@dataclass(frozen=True, slots=True)
class Event:
    id: int
    name: str
    x: int
    y: int
    pages: tuple[Page, ...]


class Reader:
    def __init__(self, data: bytes, offset: int):
        self.data = data
        self.pos = offset
        self.remaining_records = 100_000

    def fail(self, reason: str):
        raise ValueError(f"解压后偏移 0x{self.pos:x} · {reason}")

    def take(self, size: int) -> bytes:
        start = self.pos
        if start + size > len(self.data):
            self.fail("数据截断")
        self.pos += size
        return self.data[start:self.pos]

    def expect(self, marker: bytes):
        if self.take(len(marker)) != marker:
            self.fail(f"预期标记 {marker.hex()}")

    def byte(self) -> int:
        return self.take(1)[0]

    def uint(self) -> int:
        return int.from_bytes(self.take(4), "little")

    def records(self, count: int) -> range:
        # Bound the total number of allocated objects, including nested routes.
        if count > self.remaining_records:
            self.fail("记录数量超过限制")
        self.remaining_records -= count
        return range(count)

    def params(self, count: int) -> tuple[int, ...]:
        return struct.unpack(f"<{count}i", self.take(4 * count))

    def string(self) -> str:
        size = self.uint()
        if not size or size > 1024 * 1024:
            self.fail("无效的字符串长度")
        raw = self.take(size)
        if raw[-1] != 0:
            self.fail("字符串缺少结束符")
        try:
            return raw[:-1].decode("utf-8")
        except UnicodeDecodeError:
            self.fail("字符串不是 UTF-8")

    def route(self) -> Route:
        settings = tuple(self.take(6))
        steps = []
        for _ in self.records(self.uint()):
            steps.append(Step(self.byte(), self.params(self.byte())))
            self.expect(b"\x01\x00")
        return Route(settings, tuple(steps))

    def command(self) -> Command:
        count = self.byte()
        if not count:
            self.fail("指令缺少操作码")
        opcode = self.uint()
        args = self.params(count - 1)
        indent = self.byte()
        texts = tuple(self.string() for _ in self.records(self.byte()))
        flag = self.byte()
        if flag not in (0, 1):
            self.fail("未知的移动路线标记")
        route = self.route() if flag else None
        self.expect(b"\x00")
        return Command(opcode, indent, args, texts, route)

    def page(self) -> Page:
        self.expect(b"\x79")
        self.take(4)  # graphic ID
        graphic = self.string()
        self.take(4)  # direction, pattern, opacity and blend
        trigger = self.byte()
        self.take(36)  # four conditions, not evaluated yet
        route = self.route()
        commands = tuple(self.command() for _ in self.records(self.uint()))
        self.take(7)  # page options
        self.expect(b"\x7a")
        return Page(graphic, trigger, route, commands)

    def event(self) -> Event:
        self.expect(b"\x6f\x39\x30\x00\x00")
        event_id = self.uint()
        name = self.string()
        x, y, count = self.uint(), self.uint(), self.uint()
        self.take(4)
        pages = tuple(self.page() for _ in self.records(count))
        self.expect(b"\x70")
        return Event(event_id, name, x, y, pages)


def read_events(data: bytes, offset: int, count: int) -> tuple[Event, ...]:
    reader = Reader(data, offset)
    events = tuple(reader.event() for _ in reader.records(count))
    reader.expect(b"\x66")
    if reader.pos != len(data):
        reader.fail("地图结束符后有额外数据")
    return events
