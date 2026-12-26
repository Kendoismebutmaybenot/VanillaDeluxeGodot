#!/usr/bin/env python3
"""Writes core/achievements/ds_symbols.txt: where the variables of the game lie in the memory of the DS.

Usage: make_symbols.py FOLDER       FOLDER = config/usa/arm9 of the decompilation (tylzars/nsmbds)

Only needed again when variables of the game are renamed. core/build.py core.lib has to be done before: names that the
program does not have are left out, and of the functions only those whose address the game stores somewhere.
The file has names and addresses, nothing out of the ROM.

  [module first data end]   addresses in hexadecimal, data: behind the program code. ov010 is overlay 10, the others are always loaded
  offset name            a variable, offset from the first address of the module
  offset name f          a function, t = one in the short instruction set
"""
import re
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
LINE = re.compile(r"^(\S+) kind:(\w+)(?:\((\w*)([^)]*)\))? addr:0x([0-9a-f]+)")


def read_object(path):
    """External names an object defines: name -> is it a function, and the names whose address it uses as a number."""
    b = path.read_bytes()
    machine, sections, _, symbols_at, count, optional, _ = struct.unpack_from("<HHIIIHH", b, 0)
    if machine != 0x14c:
        return {}, set()
    strings = symbols_at + count * 18
    names, defined, i = [], {}, 0
    while i < count:
        raw = b[symbols_at + i * 18:symbols_at + i * 18 + 18]
        value, section, kind, storage, more = struct.unpack_from("<IhHBB", raw, 8)
        if raw[:4] == b"\0\0\0\0":
            at = strings + struct.unpack_from("<I", raw, 4)[0]
            name = b[at:b.index(b"\0", at)].decode()
        else:
            name = raw[:8].rstrip(b"\0").decode()
        names += [name] * (1 + more)
        if storage == 2 and (section > 0 or (section == 0 and value > 0)):
            defined[name[1:]] = kind == 0x20
        i += 1 + more
    used = set()
    for s in range(sections):
        h = 20 + optional + s * 40
        relocations, number = struct.unpack_from("<I", b, h + 24)[0], struct.unpack_from("<H", b, h + 32)[0]
        if struct.unpack_from("<I", b, h + 36)[0] & 0x01000000:   # more than 65535
            number = struct.unpack_from("<I", b, relocations)[0]
        for r in range(number):
            _, symbol, kind = struct.unpack_from("<IIH", b, relocations + r * 10)
            if kind == 6:
                used.add(names[symbol][1:])
    return defined, used


def main():
    root = Path(sys.argv[1])
    defined, used = {}, set()
    objects = [p for p in (REPO / "core/build/obj").glob("*.obj") if not p.name.endswith("_test.obj")]
    for p in objects:
        d, u = read_object(p)
        defined.update(d)
        used |= u
    modules = [("main", root)] + [(n, root / n) for n in ("itcm", "dtcm", "autoload_2", "autoload_3")]
    modules += [(p.name, p) for p in sorted((root / "overlays").iterdir())]
    seen, lines, missing, functions = {}, [], [], 0
    for name, folder in modules:
        text = (folder / "symbols.txt").read_text() if (folder / "symbols.txt").exists() else ""
        ranges = re.findall(r"^    \.\w+\s+start:0x([0-9a-f]+) end:0x([0-9a-f]+) kind:", (folder / "delinks.txt").read_text(), re.M)
        if not ranges:
            continue
        first, end = min(int(a, 16) for a, _ in ranges), max(int(b, 16) for _, b in ranges)
        data = [int(a, 16) for a in re.findall(r"^    \.(?:data|bss)\s+start:0x([0-9a-f]+) end:0x[0-9a-f]+ kind:", (folder / "delinks.txt").read_text(), re.M)]
        lines.append(f"[{name} {first:x} {min(data + [end]):x} {end:x}]")
        found = sorted(filter(None, map(LINE.match, text.splitlines())), key=lambda m: int(m[5], 16))
        for i, m in enumerate(found):
            symbol, kind, mode, address = m[1], m[2], m[3], int(m[5], 16)
            if i and closed and closed < address:       # what follows a variable of a known size is something else
                lines.append(f"{closed - first:x} -")
            told = re.search(r"size=0x([0-9a-f]+)", (mode or "") + (m[4] or ""))
            many = re.search(r"\[(\d+)\]", m[4] or "")
            size = int(told[1], 16) if told else int(many[1]) * {"word": 4, "short": 2, "byte": 1}.get(mode, 0) if many else 0
            closed = address + size if size and kind != "function" else 0
            if kind == "label":
                continue
            if kind == "function":
                if symbol not in used or not defined.get(symbol):
                    continue
                functions += 1
            elif symbol not in defined:
                # Everything counts for where the one before it ends
                lines.append(f"{address - first:x} -")
                missing.append((name, symbol, address))
                continue
            if symbol in seen:
                print("two of the same name:", symbol, name, seen[symbol])
                continue
            seen[symbol] = name
            lines.append(f"{address - first:x} {symbol}" + (" " + mode[0].replace("a", "f") if kind == "function" else ""))
    out = REPO / "core/achievements/ds_symbols.txt"
    out.write_text("\n".join(lines) + "\n", newline="\n")
    print(f"{len(seen) - functions} variables, {functions} functions, {len(missing)} variables that the program does not have")
    if "--missing" in sys.argv:
        for m in missing:
            print("  %s %s %x" % m)


main()
