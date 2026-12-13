"""Interactive desktop inspector for the WOLF 3.739 sample title."""

import argparse
from collections import Counter
from pathlib import Path
import tkinter as tk

from wolf_title import destination, plain_text, read_title

BG = "#101821"
PANEL = "#1b2836"
INK = "#edf3f7"
MUTED = "#a7bbca"
MINT = "#7ee1bd"
GOLD = "#ffc16a"
TILES = ("#203342", "#355861", "#2f475a", "#476d74", "#63594b", "#425468", "#394f52")


class Preview:
    def __init__(self, win: tk.Tk, data: Path):
        self.win = win
        self.data = data
        self.title = read_title(data)
        self.selected = 0
        self.position = 0
        self.messages = []
        self.target = None
        self.notice = ""
        self.in_menu = True

        win.title("WOLF  /  标题事件预览")
        win.resizable(False, False)
        self.canvas = tk.Canvas(win, width=980, height=624, bg=BG, highlightthickness=0)
        self.canvas.pack()
        self.canvas.bind("<Button-1>", self.click)
        self.canvas.bind("<Motion>", self.hover)
        self.canvas.bind("<Leave>", lambda _: self.clear_hover())
        self.photo = tk.PhotoImage(master=win, file=str(self.title.image))
        w, h = self.photo.width(), self.photo.height()
        if not w or not h or w > 640 or h > 480:
            raise ValueError("标题图片超出预览范围")
        self.photo = self.photo.zoom(min(640 // w, 480 // h))
        if len(self.title.choices) > 6:
            raise ValueError("暂时最多预览六个选项")
        win.bind("<KeyPress>", self.key)
        self.draw()

    def key(self, event):
        key = event.keysym.lower()
        if key in ("escape", "x"):
            self.back()
        elif key in ("return", "space", "z"):
            self.advance()
        elif self.in_menu and key in ("up", "down"):
            step = 1 if key == "down" else -1
            self.selected = (self.selected + step) % len(self.title.choices)
            self.draw()

    def back(self):
        self.in_menu = True
        self.messages = []
        self.notice = ""
        self.target = None
        self.position = 0
        self.draw()

    def choose(self, index):
        self.selected = index
        self.in_menu = False
        for c in self.title.choices[index].commands:
            if c.opcode == 130:
                try:
                    self.target = destination(self.data, c)
                except (OSError, ValueError) as exc:
                    self.notice = str(exc)
                    break
            elif c.opcode == 101 and c.texts:
                self.messages.append(plain_text(c.texts[0]))
            elif c.opcode == 210:
                self.notice = f"公共事件调用\n参数  {c.args}\n\n尚未执行公共事件，未读取存档。"
                break
            elif c.opcode == 175:
                self.win.destroy()
                return
        self.draw()

    def advance(self):
        if self.in_menu:
            self.choose(self.selected)
        elif self.position + 1 < len(self.messages):
            self.position += 1
            self.draw()
        else:
            self.back()

    def text(self, x, y, value, size=15, color=INK, bold=False, **kw):
        return self.canvas.create_text(
            x, y, text=value, fill=color, anchor="nw",
            font=("Microsoft YaHei UI", -size, "bold" if bold else "normal"), **kw,
        )

    def click(self, _):
        action = self.actions.get(self.canvas.find_withtag("current"))
        if action:
            action()

    def clear_hover(self):
        self.canvas.configure(cursor="")
        if self.hovered is not None:
            self.map_info()
            self.hovered = None

    def hover(self, _):
        current = self.canvas.find_withtag("current")
        self.canvas.configure(cursor="hand2" if current in self.actions else "")
        event = self.dots.get(current)
        if event is not self.hovered:
            self.hovered = event
            self.map_info(f"#{event.id}   {event.name}" if event else None)

    def button(self, y, label, action, active=False):
        canvas = self.canvas
        rect = canvas.create_rectangle(704, y, 936, y + 49, fill=MINT if active else BG,
                                       outline="")
        text = self.text(720, y + 12, label, 17, BG if active else INK, True)
        self.actions[(rect,)] = self.actions[(text,)] = action

    def draw(self):
        c = self.canvas
        c.delete("all")
        self.actions = {}
        self.dots = {}
        self.hovered = None
        c.configure(cursor="")
        self.text(24, 21, "WOLF", 23, MINT, True)
        self.text(116, 26, "标题事件预览   /   TitleMap.mps", 16, INK)
        self.text(710, 29, "静态分支预览  ·  不写入存档", 14, MUTED)
        c.create_rectangle(24, 72, 664, 552, fill="#090e13", outline="")
        c.create_rectangle(684, 72, 956, 552, fill=PANEL, outline="")
        if self.target:
            self.draw_map()
        else:
            c.create_image(344, 312, image=self.photo)
        if self.in_menu:
            self.text(704, 98, "选择分支", 22, INK, True)
            self.text(704, 137, "102   /   显示选项", 14, MUTED)
            for i, choice in enumerate(self.title.choices):
                self.button(178 + i * 59, choice.label, lambda i=i: self.choose(i), i == self.selected)
            self.text(24, 578, "↑ ↓  选择      Enter / Z  确认      鼠标点击选项", 15, MUTED)
            return

        self.text(704, 94, self.title.choices[self.selected].label, 19, MINT, True)
        if self.messages:
            self.text(704, 142, f"对白   {self.position + 1} / {len(self.messages)}", 15, MUTED)
            self.text(704, 186, self.messages[self.position], 16, width=232)
        else:
            self.text(704, 152, self.notice or "此分支没有可预览的对白。", 15, width=232)
        last = self.position + 1 >= len(self.messages)
        self.button(480, "返回标题" if last else "下一句    →", self.advance, True)
        self.text(24, 578, "Enter / Z  继续      Esc / X  返回标题", 15, MUTED)

    def draw_map(self):
        m = self.target
        size = min(640 / m.width, 480 / m.height)
        colors = {tile: TILES[i % len(TILES)]
                  for i, (tile, _) in enumerate(Counter(m.tiles).most_common())}
        c = self.canvas
        for i, tile in enumerate(m.tiles):
            x, y = 24 + (i // m.height) * size, 72 + (i % m.height) * size
            c.create_rectangle(x, y, x + size, y + size, fill=colors[tile], outline="")
        for event in m.events:
            x, y = 24 + event.x * size, 72 + event.y * size
            dot = c.create_oval(x + 2, y + 2, x + size - 2, y + size - 2,
                                fill=GOLD, outline=BG)
            self.dots[(dot,)] = event
        x, y = 24 + m.x * size, 72 + m.y * size
        c.create_rectangle(x, y, x + size, y + size, fill=MINT, outline=INK, width=2)
        self.text(704, 412, "色块为图块编号示意", 13, MUTED)
        self.text(704, 436, "■ 落点", 14, MINT)
        self.text(790, 436, "● 事件（悬停查看）", 14, GOLD)
        self.map_info()

    def map_info(self, label=None):
        m = self.target
        self.canvas.delete("map_info")
        self.text(365, 578, label or f"{m.name}   ·   落点 ({m.x}, {m.y})   ·   {len(m.events)} 个事件",
                  14, GOLD, tags="map_info")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="含 Data 目录的游戏根目录")
    args = parser.parse_args()
    try:
        win = tk.Tk()
        Preview(win, args.game / "Data")
        win.mainloop()
    except (OSError, ValueError, tk.TclError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
