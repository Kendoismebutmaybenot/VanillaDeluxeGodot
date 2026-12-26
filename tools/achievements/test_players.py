#!/usr/bin/env python3
"""Achievements as players use them: three made-up players, a made-up server on this PC, and the real game.

Usage: test_players.py --rom GAME.nds --engine ENGINE --work FOLDER [--port N]

FOLDER is emptied of the files of the last run. No account is needed and nothing leaves this PC. No window, no sound.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def option(name, other=None):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv[:-1] else other


def main():
    rom, engine, work, port = option("--rom"), option("--engine"), option("--work"), option("--port", "28650")
    if not (rom and engine and work):
        sys.exit(__doc__)
    work = Path(work).resolve()
    (work / "saves").mkdir(parents=True, exist_ok=True)
    for f in ("state.json", "achievements.json", "settings.json", "core.cfg", "result.txt"):
        (work / f).unlink(missing_ok=True)
    for f in (work / "saves").rglob("*.*"):
        f.unlink()
    server = subprocess.Popen([sys.executable, REPO / "core/achievements/tests/fake_server.py", port, work], creationflags=0x08000000 if os.name == "nt" else 0)
    env = dict(os.environ, VD_RA_HOST=f"http://127.0.0.1:{port}", VD_ROM=str(Path(rom).resolve()), VD_OUT=str(work).replace("\\", "/"), VD_NO_USB="1", VD_MUTE="1", SDL_JOYSTICK_HIDAPI="0",
               APPDATA=str(work / "appdata"), LOCALAPPDATA=str(work / "appdata"))
    (work / "appdata").mkdir(exist_ok=True)
    try:
        run = subprocess.run([engine, "--headless", "--audio-driver", "Dummy", "--path", str(REPO), "res://scripts/core/tests/cheevo_tests.tscn"], env=env, timeout=900, creationflags=0x08000000 if os.name == "nt" else 0)
        seen = json.loads((work / "state.json").read_text())
        print((work / "result.txt").read_text(encoding="utf-8"))
        print(f"{seen['requests']} requests, {seen['wrong']} of them wrong (hardcore, a leaderboard, another address or no user agent of ours)")
        sys.exit(run.returncode or (1 if seen["wrong"] else 0))
    finally:
        server.terminate()


main()
