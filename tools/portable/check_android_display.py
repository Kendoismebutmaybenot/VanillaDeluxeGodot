"""Check an Android portrait title screenshot from the default 720x1280 test AVD.

Run after the intro. The cartridge verifier reads the core's buffers before
Godot composites them, so it cannot detect black TextureRects on its own.
Requires Pillow. No screenshots or game data are bundled.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageStat


def check(path):
    with Image.open(path) as raw:
        if raw.size != (720, 1280):
            raise ValueError("Use the default VD104 portrait AVD at 720x1280")
        frame = raw.convert("RGB")
    # Stay inside both game images. The on-screen controls and even the
    # edge of the letterbox can otherwise pass a contrast check on their own.
    for label, box in [("top", (100, 110, 610, 490)),
                       ("bottom", (100, 545, 610, 980))]:
        region = frame.crop(box)
        if min(ImageStat.Stat(region).stddev) < 15 or region.getcolors(64) is not None:
            raise ValueError(f"{path.name}: {label} game picture missing or flat")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("screenshots", type=Path, nargs="+")
    for screenshot in parser.parse_args().screenshots:
        check(screenshot)
        print(f"{screenshot.name}: both game pictures visible")
