#!/usr/bin/env python3
"""Генератор иконок Euler Whiteboard.

Рисуется на сетке 16×16 «пикселями» и масштабируется методом NEAREST, поэтому
на всех размерах остаётся резким (никакого сглаживания и полупрозрачных краёв).
Палитра совпадает с web/css/theme.css.

    python3 scripts/make-icons.py            # перегенерировать PNG + SVG
"""

from __future__ import annotations

from pathlib import Path

from PIL import Image

GRID = 16
SIZES = (16, 32, 48, 64, 128, 256, 512)

PAPER = (255, 253, 248, 255)   # --paper
INK = (46, 28, 32, 255)        # --ink
BRAND = (143, 76, 86, 255)     # --chrome-dark

ROOT = Path(__file__).resolve().parent.parent
ICONS = ROOT / "packaging" / "icons"


def build_grid() -> list[list[tuple[int, int, int, int]]]:
    grid = [[PAPER for _ in range(GRID)] for _ in range(GRID)]

    # рамка в один пиксель
    for i in range(GRID):
        grid[0][i] = grid[GRID - 1][i] = INK
        grid[i][0] = grid[i][GRID - 1] = INK

    # монограмма «E», 5×7, столбцы 5..9, строки 4..10
    strokes = [
        (4, range(5, 10)),   # верхняя перекладина
        (5, (5,)),
        (6, (5,)),
        (7, range(5, 9)),    # средняя перекладина
        (8, (5,)),
        (9, (5,)),
        (10, range(5, 10)),  # нижняя перекладина
    ]
    for row, cols in strokes:
        for col in cols:
            grid[row][col] = INK

    # штрих пера под монограммой
    for col in range(3, 13):
        grid[12][col] = BRAND
    grid[13][3] = BRAND
    grid[13][12] = BRAND

    return grid


def write_png(grid, size: int, path: Path) -> None:
    small = Image.new("RGBA", (GRID, GRID))
    for y in range(GRID):
        for x in range(GRID):
            small.putpixel((x, y), grid[y][x])
    big = small.resize((size, size), Image.Resampling.NEAREST)
    path.parent.mkdir(parents=True, exist_ok=True)
    big.save(path, format="PNG", optimize=True)


def write_svg(grid, path: Path) -> None:
    def hexa(rgba):
        return "#%02x%02x%02x" % rgba[:3]

    rects = []
    for y in range(GRID):
        for x in range(GRID):
            rects.append(
                f'<rect x="{x}" y="{y}" width="1" height="1" fill="{hexa(grid[y][x])}"/>'
            )
    svg = (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {GRID} {GRID}" '
        f'width="{GRID}" height="{GRID}" shape-rendering="crispEdges">\n'
        + "\n".join(rects)
        + "\n</svg>\n"
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(svg, encoding="utf-8")


def main() -> None:
    grid = build_grid()
    for size in SIZES:
        out = ICONS / "hicolor" / f"{size}x{size}" / "apps" / "euler-whiteboard.png"
        write_png(grid, size, out)
        print(f"{out.relative_to(ROOT)}  {out.stat().st_size} B")
    svg = ICONS / "euler-whiteboard.svg"
    write_svg(grid, svg)
    print(f"{svg.relative_to(ROOT)}  {svg.stat().st_size} B")


if __name__ == "__main__":
    main()
