#!/usr/bin/env python3
"""Turns the Sora TTFs in tools/fonts/sora into LVGL fonts in src/ui/fonts.

The 480x272 screens are drawn in Sora at the sizes in the mockup. Each weight/size
pair is one file.

    python3 tools/make_fonts.py
"""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "tools" / "fonts" / "sora"
OUT = ROOT / "src" / "ui" / "fonts"

# Mockup pixels at 480x272.
SIZES = {
    400: [11, 12, 13, 14],
    600: [10, 11, 12, 13, 14, 15, 16, 17],
    700: [11, 12, 13, 14, 17, 22, 24, 28, 34],
}
WEIGHT_FILE = {400: "Sora-Regular.ttf", 600: "Sora-SemiBold.ttf", 700: "Sora-Bold.ttf"}
RANGE = "0x20-0x7E,0xB0,0xB7"  # Latin, digits, punctuation, degree, middle dot


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for weight, sizes in SIZES.items():
        ttf = SRC / WEIGHT_FILE[weight]
        for size in sizes:
            name = f"sora_{weight}_{size}"
            dest = OUT / f"{name}.c"
            subprocess.check_call([
                "npx", "--yes", "lv_font_conv",
                "--font", str(ttf.relative_to(ROOT)),
                "--size", str(size),
                "--bpp", "4",
                "--format", "lvgl",
                "--lv-include", "lvgl.h",
                "--range", RANGE,
                "--force-fast-kern-format",
                "--no-compress",
                "-o", str(dest.relative_to(ROOT)),
            ], cwd=ROOT)
            # lv_font_conv writes the paths it was given into the header comment.
            text = dest.read_text().replace(str(ROOT) + "/", "")
            dest.write_text(text)
            print(f"wrote {dest.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
