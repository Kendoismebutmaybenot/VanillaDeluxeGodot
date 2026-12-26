#!/usr/bin/env python3
"""Writes core/achievements/ds_layouts.txt: objects of the game that have another shape here than on the DS.

Usage: make_layouts.py [-j N]

The game has room for more than two players here (PLAYER_PLACES in core/game/include/types.h), so some objects are longer and
what follows such a list lies further back. The compiler tells the layout of all classes twice, once with the numbers of the
original. Needed again after a change of a class. "--check" only compares with the file.

  TYPE ds_size size                 bytes on the DS and here, hexadecimal
   ds_offset offset length          a piece that is the same on both sides
  = variable TYPE                   a variable of such a class. All others are on the heap
"""
import json
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "core"))
sys.dont_write_bytecode = True
import build  # noqa: E402

FIELD = re.compile(r"^\s*(\d+)(?::[\d-]+)? \| ( *)(.*)$")
END = re.compile(r"\[sizeof=(\d+)")
KEY = re.compile(r"^(?:struct|class|union) ")


def records(text):
    """name -> (size, [(offset, depth, text)])"""
    out = {}
    for part in text.split("*** Dumping AST Record Layout")[1:]:
        lines, size = [], 0
        for l in part.splitlines():
            m = FIELD.match(l)
            if m:
                lines.append((int(m[1]), len(m[2]) // 2, m[3]))
            m = END.search(l)
            if m:
                size = int(m[1])
                break
        if lines:
            out[KEY.sub("", lines[0][2]).split(" (")[0]] = (size, lines)
    return out


def compile_all(folder, jobs):
    files = [f for _, fs in build.read_link_order() for f in fs if f.endswith(".cpp") and f not in build.REPLACED]
    roots = [build.GAME / "include"] + sorted(p for p in build.GAME.glob("libs/**/include"))
    inc = [f"-ivfsoverlay{folder / 'overlay.yaml'}"] if folder else []
    inc += [f"-I{build.CORE / d}" for d in ("compat", "hw", "platform", "coop", "deluxe")] + [f"-I{r}" for r in roots] + ["-include", "compat.h"]
    flags = [f for f in build.GAME_FLAGS if not f.startswith("-g")]
    clang = str(build.find_clang() / "clang++.exe")

    def one(f):
        extra = build.FILE_FLAGS.get(f, "").split()
        p = subprocess.run([clang, *flags, *inc, *extra, "-x", "c++", "-std=c++98", "-fcheck-new", "-Xclang", "-fno-wchar", "-fsyntax-only", "-Xclang", "-fdump-record-layouts-complete", str(build.GAME / f)],
                           capture_output=True, text=True, creationflags=0x08004000)
        return f, records(p.stdout), p.stderr if p.returncode else ""

    all_of_them = {}
    with ThreadPoolExecutor(jobs) as pool:
        for f, r, error in pool.map(one, files):
            if error and not (folder and "fatal error" not in error):   # lists that name four players do not fit there, the classes do
                sys.exit(f"{f}: {error[:600]}")
            for name, record in r.items():
                if name in all_of_them and all_of_them[name][0] != record[0]:
                    print("two classes of the same name:", name, f, all_of_them[name][0], record[0])
                    continue
                all_of_them[name] = record
    return all_of_them


ARRAY = re.compile(r"^(?:struct |class |union )?([\w:]+)((?:\[\d+\])+) ?(\w*)$")


def leaves(records_of, name, base=0, path="", depth=0):
    """Every member of a class with its offset. Lists of classes are taken apart, other lists stay whole."""
    out = []
    size, lines = records_of[name]
    stack = []
    for i, (offset, level, text) in enumerate(lines[1:], 1):
        stack = stack[:level - 1] + [text]
        inner = i + 1 < len(lines) and lines[i + 1][1] > level
        if inner:
            continue
        full = path + "/".join(re.sub(r"\[\d+\]", "[]", s) for s in stack)
        m = ARRAY.match(text)
        if m and m[1] in records_of and depth < 6:
            count = 1
            for n in re.findall(r"\d+", m[2]):
                count *= int(n)
            step = records_of[m[1]][0]
            for k in range(count):
                out.append((base + offset + k * step, f"{full}#{k}", step))
                out += leaves(records_of, m[1], base + offset + k * step, f"{full}#{k}/", depth + 1)
            continue
        out.append((base + offset, full, 0))
    return out


def main():
    jobs = int(sys.argv[sys.argv.index("-j") + 1]) if "-j" in sys.argv else 2
    here = compile_all(None, jobs)
    with tempfile.TemporaryDirectory() as d:
        text = (build.GAME / "include/types.h").read_text()
        for name in ("PLAYER_SLOTS", "PLAYER_PLACES"):
            text, n = re.subn(rf"(#define {name}) \d+", r"\1 2", text)
            assert n == 1
        (Path(d) / "types.h").write_text(text)
        real = build.GAME / "include"           # the compiler sees the other file at the place of this one
        (Path(d) / "overlay.yaml").write_text(json.dumps({"version": 0, "case-sensitive": "false", "roots": [{"type": "directory", "name": str(real), "contents": [
            {"type": "file", "name": "types.h", "external-contents": str(Path(d) / "types.h")}]}]}))
        there = compile_all(Path(d), jobs)
    lines, count = [], 0
    for name in sorted(here):
        if name not in there or here[name] == there[name]:
            continue
        a = {p: o for o, p, _ in leaves(there, name)}
        b = {p: o for o, p, _ in leaves(here, name)}
        both = sorted({(a[p], b[p]) for p in a if p in b})
        if there[name][0] == here[name][0] and all(x == y for x, y in both):
            continue
        only = sorted(a[p] for p in a if p not in b)
        if only:
            print(name, "has members only on the DS at", only[:5])
        pieces = []
        for i, (x, y) in enumerate(both):
            end = both[i + 1][0] if i + 1 < len(both) else there[name][0]
            if end == x:
                continue
            if pieces and pieces[-1][1] - pieces[-1][0] == y - x and pieces[-1][0] + pieces[-1][2] == x:
                pieces[-1][2] += end - x
            else:
                pieces.append([x, y, end - x])
        lines.append(f"{name} {there[name][0]:x} {here[name][0]:x}")
        lines += [f" {x:x} {y:x} {n:x}" for x, y, n in pieces]
        count += 1
    names = {l.split()[0] for l in lines if not l.startswith(" ")}
    for source in sorted((build.GAME / "src").rglob("*.cpp")):
        for m in re.finditer(r"^(\w+) (g\w+)( =.*)?;", source.read_text(encoding="utf-8"), re.M):
            if m[1] in names:
                lines.append(f"= {m[2]} {m[1]}")
    out = REPO / "core/achievements/ds_layouts.txt"
    text = "\n".join(lines) + "\n"
    if "--check" in sys.argv:
        sys.exit(0 if out.read_text() == text else "ds_layouts.txt does not fit the classes any more: run make_layouts.py")
    out.write_text(text, newline="\n")
    print(f"{count} of {len(here)} classes have another shape")


main()
