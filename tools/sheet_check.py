"""Validate raw four-column sheets BEFORE any alpha cleanup or frame extraction."""
from pathlib import Path
from PIL import Image


def validate(sheet, rows, label, count=None):
    if "A" not in sheet.getbands():
        raise ValueError(f"{label}: missing transparency. Regenerate the sheet.")
    alpha = sheet.getchannel("A")
    w, h = sheet.size
    for i in range(count or rows * 4):
        x, y = i % 4, i // 4
        cell = alpha.crop((x*w//4, y*h//rows, (x+1)*w//4, (y+1)*h//rows))
        hist = cell.histogram()
        pixels = cell.width * cell.height
        bounds = cell.point(lambda a: 255 if a > 45 else 0).getbbox()
        if hist[0] < pixels * .35 or sum(hist[240:]) < pixels * .02:
            raise ValueError(f"{label} cell {i+1}: suspect matte or empty art. Regenerate.")
        l, t, r, b = bounds
        if min(l, t, cell.width-r, cell.height-b) < 2:
            raise ValueError(f"{label} cell {i+1}: clipped art. Regenerate.")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sheets", nargs="+", type=Path)
    parser.add_argument("--rows", type=int, choices=(2, 4), default=2)
    args = parser.parse_args()
    for path in args.sheets:
        with Image.open(path) as image:
            validate(image, args.rows, path)
        print("PASS", path)
