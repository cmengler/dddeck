#!/usr/bin/env python3
"""Checks which folders of src/ include which, and that colours and fonts come from the theme.

    app -> features -> ui -> bambuddy        platform/ is below them all

No feature includes another one, and only *_esp32 files in bambuddy/ may use platform/.
Colour codes and direct font choices belong in ui/theme.h, ui/fonts.* and ui/components/.

tools/layer_exceptions.txt lists what broke these rules when they were introduced. The check
fails on anything new, and on a listed exception that is gone, so the list only gets shorter.

Usage: python3 tools/check_layers.py [--update]     --update rewrites the list
"""
import collections
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
LIST = ROOT / "tools" / "layer_exceptions.txt"
MAY_USE = {
    "app": {"app", "features", "ui", "bambuddy", "platform"},
    "features": {"ui", "bambuddy", "platform"},  # and its own folder
    "ui": {"ui", "bambuddy"},                    # and platform/display.h
    "bambuddy": {"bambuddy"},
    "platform": {"platform"},
    "sim": {"app", "features", "ui", "bambuddy", "platform", "sim"},
}
COLOUR = re.compile(r"\b0x[0-9A-Fa-f]{6}\b")
FONT = re.compile(r"\bsora_font\(|\blv_font_montserrat_\d+|\b(?:words|text)\([^;\n]*?\b(?:400|600|700), \d")


def without_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def allowed(path, target):
    top, to = path.split("/")[0], target.split("/")[0]
    if top == "features" and to == "features":
        return path.split("/")[1] == target.split("/")[1]
    if top == "ui" and target == "platform/display.h":
        return True
    if top == "bambuddy" and to == "platform":
        return "_esp32." in path
    return to in MAY_USE[top]


def problems():
    found = collections.Counter()
    for file in sorted(SRC.rglob("*")):
        path = file.relative_to(SRC).as_posix()
        if file.suffix not in (".h", ".c", ".cpp") or path.startswith("ui/fonts/"):
            continue
        code = without_comments(file.read_text(encoding="utf-8"))
        for target in re.findall(r'^\s*#\s*include\s+"([^"]+)"', code, re.M):
            if not (SRC / target).exists():
                if (file.parent / target).exists():
                    found[f"{path}: write {target} as a path from src/"] += 1
                continue  # a library's
            if not allowed(path, target):
                found[f"{path}: includes {target}"] += 1
        styled = path.startswith(("app/", "features/", "ui/")) and not (
            path.startswith(("ui/theme.", "ui/fonts.", "ui/components/")) or path == "ui/icons.c")
        if styled:
            if n := len(COLOUR.findall(code)):
                found[f"{path}: colour codes"] = n
            if n := len(FONT.findall(code)):
                found[f"{path}: direct font choices"] = n
    return found


def main():
    now = problems()
    if "--update" in sys.argv:
        LIST.write_text("".join(f"{n} {what}\n" for what, n in sorted(now.items())), encoding="utf-8")
        print(f"wrote {len(now)} exceptions to {LIST.relative_to(ROOT)}")
        return 0
    listed = collections.Counter()
    for line in LIST.read_text(encoding="utf-8").splitlines() if LIST.exists() else []:
        n, what = line.split(" ", 1)
        listed[what] = int(n)
    bad = 0
    for what in sorted(now | listed):
        if now[what] > listed[what]:
            print(f"not allowed: {what} ({now[what]}, listed {listed[what]})")
            bad += 1
        elif now[what] < listed[what]:
            print(f"fixed, so shorten the list with --update: {what} ({now[what]}, listed {listed[what]})")
            bad += 1
    print(f"{bad} problems; {len(listed)} listed exceptions")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
