"""Wrong start descriptions of open games, on purpose: thousands of them, each program does some hundred. A program that crashes or hangs is
started again behind the description that did it, and its number is written down.

    py -3.12 coop/tests/fuzz_visit.py ROM STARTS FIRST COUNT [PROGRAMS] [STEPS]

STARTS comes from visit_test.exe --starts. Everything runs at the lowest priority, without a window and without sound."""
import subprocess, sys, threading, time, pathlib

rom, starts, first, count = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
programs = int(sys.argv[5]) if len(sys.argv) > 5 else 2
steps = sys.argv[6] if len(sys.argv) > 6 else "300"
exe = str(pathlib.Path(__file__).parents[2] / "build" / "visit_test.exe") if len(sys.argv) < 8 else sys.argv[7]
bad, done, lock = [], [0], threading.Lock()


def run(a, b):
    while a < b:
        p = subprocess.Popen([exe, rom, "--fuzz", starts, str(a), str(min(b - a, 100)), steps], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
                             creationflags=0x08000000 | 0x40)       # no window, idle priority
        last, told, heard = a, [], [time.time()]
        def watch():
            while p.poll() is None:
                if time.time() - heard[0] > 60: told.append("HANGS"); p.kill(); return
                time.sleep(0.5)
        w = threading.Thread(target=watch); w.start()
        fine = False
        for line in p.stdout:
            heard[0] = time.time()
            if line.strip().isdigit(): last = int(line); told[:] = []
            elif line.startswith("fine"): fine = True
            else: told.append(line.strip())
        p.wait(); w.join()
        with lock:
            if fine: done[0] += min(b - a, 100)
            else:
                done[0] += last - a + 1
                bad.append((last, p.returncode, told[:6]))
                print(f"seed {last}: exit {p.returncode & 0xffffffff:08x} {' | '.join(told[:6])[:400]}", flush=True)
        a = a + 100 if fine else last + 1


step = count // programs
all = [threading.Thread(target=run, args=(first + i * step, first + (i + 1) * step)) for i in range(programs)]
for t in all: t.start()
for t in all: t.join()
print(f"{done[0]} descriptions, {len(bad)} bad")
