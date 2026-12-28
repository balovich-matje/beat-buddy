"""Author a complete character or inspect a local BBP1 motion reference."""
import argparse
import hashlib
import io
import json
import re
from statistics import median, median_high
import struct
import tempfile
import unicodedata
from pathlib import Path

from choreography import plan

ROOT = Path(__file__).resolve().parents[1]
POSES = json.loads((ROOT / "Template/pack.json").read_text(encoding="utf8"))["poses"]
BASE = [f"pose{i}.png" for i in range(28)] + ["poseDab.png", "poseEase.png", "poseCenter.png"]
STEPS = [f"step{i}.png" for i in range(268)]
FILES = BASE + STEPS[:128]
TURN_FILES = BASE + STEPS[:144]
DASH_FILES = BASE + STEPS[:168]
METAL_FILES = BASE + STEPS[:176]
GLIDE_FILES = BASE + STEPS[:188]
WHEEL_FILES = BASE + STEPS[:196]
SPIN_FILES = BASE + STEPS[:212]
TEST_FILES = BASE + STEPS
COUNTS = (31, 63, 79, 95, 111, 127, 143, 159, 175, 199, 207, 219, 227, 243, 267, 299)
LIMIT = 160 * 1024 * 1024


def validate_name(name):
    if (not name.strip() or len(name.encode()) > 256 or
            any(unicodedata.category(c).startswith("C") for c in name)):
        raise ValueError("Use a nonblank display name up to 256 UTF-8 bytes without control characters.")


def prepare(work, name, design, turns=False, dash=False, metal=False, glide=False, wheels=False, spins=False, hardjump=False, tricks=False):
    index = []
    for n, title, cells in plan(turns, dash, metal, glide, wheels, spins, hardjump, tricks):
        first = " | ".join(cells[:4])
        second = " | ".join(cells[4:])
        if len(cells) == 4:
            second = "four spare frames, unused"
        if len(cells) == 7:
            second += " | spare relaxed pose"
        prompt = (
            f"Draw {name}. {design}\n{title}. One transparent PNG, 2048 by 1024, "
            "exactly four equal columns and two equal rows. Eight separate full-body "
            "arcade pixel art sprites, consistent scale, head size, face, costume, "
            "outlines, colors and lighting. Leave clear gutters and margin around hair, "
            "hands and boots. Match foot baselines. No matte, shadows, labels or grid. "
            "Use the first approved sheet as identity reference when available. "
            "Any separate motion reference guides poses only. Face screen left for travel. "
            "Keep knees relaxed except explicit accents. Preserve momentum across poses.\n"
            f"Top row left to right: {first}\nBottom row left to right: {second}\n")
        (work / f"{n}.txt").write_text(prompt, encoding="utf8")
        for slot, pose in enumerate(cells, 1):
            index.append(dict(file=TEST_FILES[len(index)], sheet=n, cell=slot, pose=pose))
        print(title, work / f"{n}.txt", "->", work / f"{n}.png")
    (work / "frames.json").write_text(json.dumps(index, indent=2), encoding="utf8")


def manifest(slug, name, count, scale=1):
    skin = dict(id=slug, name=name, scale=scale,
                frames=dict(zip([p["id"] for p in POSES], BASE)))
    if count > 31:
        skin["footwork"] = STEPS[:count - 31]
    return dict(version=1, poses=POSES, skins=[skin])


def sheets(work, count, pixel_art=False):
    from PIL import Image
    from sheet_check import validate
    # Avoid softening the drawn pixel clusters during atlas conversion.
    filter_mode = Image.Resampling.NEAREST if pixel_art else Image.Resampling.LANCZOS
    cells = []
    for n, title, poses in plan(count >= 175, count >= 199, count >= 207, count >= 219, count >= 227, count >= 243, count >= 267, count == 299):
        if len(cells) == count:
            break
        path = work / f"{n}.png"
        with Image.open(path, formats=["PNG"]) as sheet:
            w, h = sheet.size
            if w != 2*h or w < 1024 or w > 4096:
                raise ValueError(f"{path}: expected 2:1 sheet with square cells, 1024–4096 px wide")
            validate(sheet, 2, f"{path} {title}", len(poses))
            size = w / 4
            for i in range(len(poses)):
                # Round each boundary exactly as sheet_check.validate does.
                x, y = i % 4, i // 4
                bounds = (x*w//4, y*h//2, (x+1)*w//4, (y+1)*h//2)
                cell = sheet.crop(bounds).convert("RGBA")
                cell.putalpha(cell.getchannel("A").point(lambda a: a if a > 45 else 0))
                cells.append((cell.crop(cell.getbbox()), size))
    yield from render_cells(cells, filter_mode)


def render_cells(cells, filter_mode, start=0):
    from PIL import Image
    # Keep the original scale for choreography with varying stance heights.
    scale = min(410 * cells[0][1] / cells[0][0].height,
                min(min(460 / c.height, 486 / c.width) * s for c, s in cells))
    # The two glide sheets depict the same upright stance. Register each
    # to the standing height, preserving relative knee bends within a sheet.
    glide_scale = {}
    for first, last in ((207, 211), (211, 219), (219, 227), (227, 235), (235, 243), (243, 267), (267, 275), (275, 283), (283, 291), (291, 299)):
        if start <= first and start + len(cells) >= last:
            group = cells[first-start:last-start]
            target = 410 / median_high(c.height / size for c, size in group)
            glide_scale[first] = min(target, min(min(460 / c.height, 486 / c.width) * size
                                                 for c, size in group))
    for index, (cell, size) in enumerate(cells):
        if index + start in glide_scale:
            scale = glide_scale[index + start]
        cell = cell.resize(tuple(round(d * scale / size) for d in cell.size),
                           filter_mode)
        canvas = Image.new("RGBA", (512, 512))
        left = (512 - cell.width) // 2
        # Dab through Caramelldansen share a planted pivot. Extended arms
        # and trailing hair should not shift the boots across the floor.
        if index + start >= 207 and not 227 <= index + start < 235:
            # Preserve toe offsets relative to the head throughout the glide.
            head = cell.getchannel("A").crop((0, 0, cell.width, cell.height // 4)).getbbox()
            if head:
                left = max(3, min(509 - cell.width, 256 - (head[0] + head[2]) // 2))
        elif index + start >= len(BASE) + 64:
            soles = cell.getchannel("A").crop((0, cell.height - 20, cell.width, cell.height))
            bounds = soles.point(lambda a: 255 if a > 45 else 0).getbbox()
            if bounds:
                center = (bounds[0] + bounds[2]) // 2
                left = max(3, min(509 - cell.width, 256 - center))
        canvas.alpha_composite(cell, (left, 470-cell.height))
        yield canvas


def inspect_pack(path):
    from PIL import Image
    if path.stat().st_size > LIMIT:
        raise ValueError("Pack too large")
    with path.open("rb") as f:
        def read(size):
            data = f.read(size)
            if len(data) != size:
                raise ValueError("Incomplete pack")
            return data

        def block(limit):
            size, = struct.unpack(">I", read(4))
            if not 0 < size <= limit:
                raise ValueError("Invalid block length")
            return read(size)

        magic, count, scale = struct.unpack(">4sId", read(16))
        if magic != b"BBP1" or count not in COUNTS or not .5 <= scale <= 1.5:
            raise ValueError("Invalid BBP1 header")
        name = block(256).decode()
        validate_name(name)
        frames = []
        for _ in range(count):
            data = block(2 * 1024 * 1024)
            with Image.open(io.BytesIO(data), formats=["PNG"]) as im:
                if max(im.size) > 512 or im.is_animated:
                    raise ValueError("Expected a single PNG up to 512 px")
                im.load()
            frames.append(data)
        if f.read(1):
            raise ValueError("Unexpected trailing data")
    return name, scale, frames


def upright_measurements(im):
    """Height and upper silhouette width for upright, unobstructed poses."""
    alpha = im.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    box = alpha.getbbox()
    if not box:
        raise ValueError("Missing opaque silhouette")
    height = box[3] - box[1]
    spans = []
    for y in range(box[1], box[1] + max(1, round(.30 * height))):
        row = alpha.crop((box[0], y, box[2], y+1)).getbbox()
        if row:
            spans.append(row[2] - row[0])
    width = sorted(spans)[int(.95 * (len(spans)-1))]
    return height, width / height


def glide_warnings(measures):
    # Compare side views to side views. Diagonal turns expose more face.
    height, ratio = (median(column) for column in zip(*measures[207:211]))
    for i in range(207, 219):
        h, r = measures[i]
        if abs(h / height - 1) > .025 or (i not in range(211, 215) and
                                          abs(r / ratio - 1) > .06):
            yield f"{TEST_FILES[i]} height {h}px, upper width/height {r:.3f} (reference {height:g}px, {ratio:.3f})"


def check(folder, work, slug, name, count, scale=1):
    from PIL import Image
    pack = json.loads((folder / "pack.json").read_text(encoding="utf8"))
    for skin in pack.get("skins", []):
        skin.setdefault("scale", 1)
        if skin.get("hairTone") == "dark-brown":
            del skin["hairTone"]
    if pack != manifest(slug, name, count, scale):
        raise ValueError("Manifest mismatch. Check name, slug and ordered footwork paths.")
    previews = {bg: Image.new("RGB", (960, 120*((count+7)//8)), bg)
                for bg in ("black", "white")}
    seen = {}
    measures = [None] * count
    for i, file in enumerate(TEST_FILES[:count]):
        path = folder / file
        if path.is_symlink() or path.stat().st_size > 2 * 1024 * 1024:
            raise ValueError(file)
        with Image.open(path, formats=["PNG"]) as im:
            box = im.getbbox()
            if (im.mode != "RGBA" or im.size != (512, 512) or im.is_animated or
                    not box or min(*box[:2], 512-box[2], 512-box[3]) < 2):
                raise ValueError(f"{file}: expected unclipped 512x512 RGBA art")
            if i >= len(BASE):
                key = hashlib.sha256(im.tobytes()).digest()
                if key in seen:
                    raise ValueError(f"{file} duplicates {seen[key]}. Draw a distinct pose.")
                seen[key] = file
            if i >= 207:
                measures[i] = upright_measurements(im)
            im.thumbnail((120, 120))
            for preview in previews.values():
                preview.paste(im, (i%8*120, i//8*120), im)
    for bg, preview in previews.items():
        preview.save(work / f"{bg}.png")
    if count >= 219:
        for warning in glide_warnings(measures):
            print("REVIEW glide proportions", warning)
    print("PASS", count, "frames. Previews:", work)


def extract(path, work):
    from PIL import Image
    name, scale, frames = inspect_pack(path)
    dest = work / "reference"
    dest.mkdir()
    offset = 0
    for n, _, poses in plan(len(frames) >= 175, len(frames) >= 199, len(frames) >= 207, len(frames) >= 219, len(frames) >= 227, len(frames) >= 243, len(frames) >= 267, len(frames) == 299):
        if offset == len(frames):
            break
        sheet = Image.new("RGBA", (2048, 1024))
        for i in range(len(poses)):
            data = frames[offset]
            (dest / TEST_FILES[offset]).write_bytes(data)
            with Image.open(io.BytesIO(data)) as im:
                sheet.paste(im.convert("RGBA"), (512*(i%4), 512*(i//4)))
            offset += 1
        sheet.save(dest / f"{n}.png")
    print(name, scale, len(frames), "reference frames in", dest)


def export(folder, work, name, count):
    path = work / (folder.name + ".bbpack")
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        staged = Path(tmp) / path.name
        with staged.open("wb") as f:
            f.write(struct.pack(">4sId", b"BBP1", count, 1.0))
            for file in [None] + TEST_FILES[:count]:
                data = name.encode() if file is None else (folder / file).read_bytes()
                f.write(struct.pack(">I", len(data)))
                f.write(data)
        inspect_pack(staged)
        staged.replace(path)
    print("Exported", path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["prepare", "extract", "build", "check", "export"])
    parser.add_argument("slug")
    parser.add_argument("value", help="display name, or local .bbpack path for extract")
    parser.add_argument("--design", default="", help="character description for every prompt")
    parser.add_argument("--tricks", action="store_true", help="include full Jumpstyle 2.0 sheets")
    parser.add_argument("--hardjump", action="store_true", help="include experimental Hardjump sheets")
    parser.add_argument("--spins", action="store_true", help="include Jumpstyle spins and tricks")
    parser.add_argument("--wheels", action="store_true", help="include Jumpstyle wheel sheet 29")
    parser.add_argument("--glide", action="store_true", help="include Shuffle glide sheets 27–28")
    parser.add_argument("--metal", action="store_true", help="include all 26 sheets")
    parser.add_argument("--dash", action="store_true", help="include turns and Dash Wave sheets 21–25")
    parser.add_argument("--turns", action="store_true", help="include optional Jumpstyle sheets 21 and 22")
    parser.add_argument("--legacy", action="store_true", help="check an old 31-frame toolkit pack")
    parser.add_argument("--v09", action="store_true", help="build, check or export a 143-frame pack for 0.9.0")
    parser.add_argument("--pixel-art", action="store_true",
                        help="build with nearest-neighbor sprite scaling")
    args = parser.parse_args()
    if args.pixel_art and args.action != "build":
        parser.error("--pixel-art applies only to build")
    if args.v09 and (args.action not in ("build", "check", "export") or args.legacy):
        parser.error("--v09 requires build, check or export without --legacy")
    if (args.turns or args.dash or args.metal or args.glide or args.wheels or args.spins or args.hardjump or args.tricks) and (args.v09 or args.legacy or args.action == "extract"):
        parser.error("--turns, --dash, --metal, --glide, --wheels , --spins , --hardjump or --tricks needs a full pack and is automatic for extract")
    count = 143 if args.v09 else 299 if args.tricks else 267 if args.hardjump else 243 if args.spins else 227 if args.wheels else 219 if args.glide else 207 if args.metal else 199 if args.dash else 175 if args.turns else len(FILES)
    if args.legacy and args.action != "check":
        parser.error("--legacy is only available for check")
    slug, name = args.slug, args.value
    if not re.fullmatch("[a-z][a-z0-9-]{0,39}", slug):
        parser.error("Use a short lowercase slug starting with a letter")
    work = ROOT / ".build/art" / slug
    work.mkdir(parents=True, exist_ok=True)
    folder = ROOT / "Characters" / slug
    if args.action == "extract":
        return extract(Path(name), work)
    validate_name(name)
    if args.action == "prepare":
        return prepare(work, name, args.design, args.turns, args.dash, args.metal, args.glide, args.wheels, args.spins, args.hardjump, args.tricks)
    if args.action == "build":
        if folder.exists():
            parser.error("Pack exists. Use a fresh slug or back it up before rebuilding.")
        with tempfile.TemporaryDirectory(dir=folder.parent) as tmp:
            stage = Path(tmp) / "pack"
            stage.mkdir()
            for file, im in zip(TEST_FILES[:count], sheets(work, count, args.pixel_art)):
                im.save(stage / file)
            (stage / "pack.json").write_text(json.dumps(manifest(slug, name, count), indent=2),
                                             encoding="utf8")
            check(stage, work, slug, name, count)
            stage.rename(folder)
        return
    if args.action == "check" and args.legacy:
        return check(folder, work, slug, name, 31)
    check(folder, work, slug, name, count)
    skin = json.loads((folder / "pack.json").read_text())["skins"][0]
    if skin.get("hairTone") == "dark-brown":
        # Use the same material implementation for app and CLI exports.
        import os
        import subprocess
        from palette_test import audit, build
        exe = build()
        audit(exe, folder, work / "palette.json")
        if args.action == "export":
            archive = work / (slug + ".bbpack")
            subprocess.run([exe, "--export-pack", folder, archive], check=True,
                           env=dict(os.environ, QT_QPA_PLATFORM="offscreen"))
            inspect_pack(archive)
            print("Exported", archive)
    elif args.action == "export":
        export(folder, work, name, count)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
