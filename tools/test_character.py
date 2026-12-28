"""Exercise the public creator pipeline without any character artwork."""
import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image

import character as kit


class CharacterTest(unittest.TestCase):
    def test_glide_proportions(self):
        measures = [None] * 207 + [(408, 180/408)] * 12
        measures[211] = (408, 160/408)  # Different viewing angle.
        measures[215] = (416, 162/416)  # Similar height, smaller head.
        measures[216] = (430, 190/430)  # Correct ratio, wrong scale.
        self.assertEqual([w.split()[0] for w in kit.glide_warnings(measures)],
                         ["step184.png", "step185.png"])

    def test_round_trip(self):
        self.round_trip(False)

    def test_turns(self):
        self.round_trip(True)

    def test_dash(self):
        self.round_trip(False, True)

    def test_metal(self):
        self.round_trip(False, metal=True)

    def test_glide(self):
        self.round_trip(False, glide=True)

    def test_wheels(self):
        self.round_trip(False, wheels=True)

    def test_spins(self):
        self.round_trip(False, spins=True)

    def test_tricks(self):
        self.round_trip(False, tricks=True)

    def test_hardjump(self):
        self.round_trip(False, hardjump=True)

    def round_trip(self, turns, dash=False, metal=False, glide=False, wheels=False, spins=False, hardjump=False, tricks=False):
        files = kit.TEST_FILES if tricks else kit.TEST_FILES[:267] if hardjump else kit.SPIN_FILES if spins else kit.WHEEL_FILES if wheels else kit.GLIDE_FILES if glide else kit.METAL_FILES if metal else kit.DASH_FILES if dash else kit.TURN_FILES if turns else kit.FILES
        last = 38 if tricks else 34 if hardjump else 31 if spins else 29 if wheels else 28 if glide else 26 if metal else 25 if dash else 22 if turns else 20
        with tempfile.TemporaryDirectory() as tmp, patch.object(kit, "ROOT", Path(tmp)):
            (kit.ROOT / "Characters").mkdir()
            work = kit.ROOT / ".build/art/test"
            folder = kit.ROOT / "Characters/test"

            def run(action, value="Test"):
                args = ["character.py", action, "test", str(value)]
                if tricks and action != "extract":
                    args.append("--tricks")
                elif hardjump and action != "extract":
                    args.append("--hardjump")
                elif spins and action != "extract":
                    args.append("--spins")
                elif wheels and action != "extract":
                    args.append("--wheels")
                elif glide and action != "extract":
                    args.append("--glide")
                elif metal and action != "extract":
                    args.append("--metal")
                elif dash and action != "extract":
                    args.append("--dash")
                elif turns and action != "extract":
                    args.append("--turns")
                with patch.object(sys, "argv", args), contextlib.redirect_stdout(io.StringIO()):
                    kit.main()

            run("prepare")
            index = json.loads((work / "frames.json").read_text())
            self.assertEqual(len(index), 299 if tricks else 267 if hardjump else 243 if spins else 227 if wheels else 219 if glide else 207 if metal else 199 if dash else 175 if turns else 159)
            self.assertEqual([entry["file"] for entry in index], files)
            self.assertEqual([index[i]["sheet"] for i in (31, 63, 79, 95, 103, 111, 127, 143, 151)],
                             [5, 9, 11, 13, 14, 15, 17, 19, 20])
            # Unique solid test swatches make out-of-order cells observable.
            for n in range(1, last + 1):
                sheet = Image.new("RGBA", (1026, 513) if n == 1 else (1024, 512))
                for i, entry in enumerate(index):
                    if entry["sheet"] == n:
                        slot = entry["cell"] - 1
                        x, y = (slot % 4)*256, (slot // 4)*256
                        sheet.paste((i%256, i//256, 0, 255), (x+70, y+25, x+186, y+231))
                        if i == 95:  # Asymmetric top, centered base.
                            sheet.paste((i%256, i//256, 0, 255), (x+170, y+70, x+245, y+80))
                if n == last:
                    with self.assertRaises(FileNotFoundError):
                        run("build")
                    self.assertFalse(folder.exists())
                sheet.save(work / f"{n}.png")
            # Nearest-neighbor scaling preserves solid pixels at the boundary.
            pixel = next(kit.sheets(work, 31, pixel_art=True))
            self.assertEqual(set(pixel.getchannel("A").getdata()), {0, 255})
            run("build")
            with Image.open(folder / "step64.png") as dab:
                soles = dab.getchannel("A").crop((0, 450, 512, 470)).point(lambda a: 255 if a > 45 else 0).getbbox()
                self.assertAlmostEqual((soles[0] + soles[2]) / 2, 256, delta=1)
            run("export")
            archive = work / "test.bbpack"
            run("extract", archive)
            for i, file in enumerate(files):
                with Image.open(work / "reference" / file) as im:
                    self.assertEqual(im.getpixel((256, 256))[:2], (i%256, i//256))
            (folder / "step127.png").write_bytes((folder / "step126.png").read_bytes())
            with self.assertRaisesRegex(ValueError, "duplicates"):
                run("export")
            archive.write_bytes(archive.read_bytes()[:-1])
            with self.assertRaisesRegex(ValueError, "Incomplete"):
                kit.inspect_pack(archive)


if __name__ == "__main__":
    unittest.main()
