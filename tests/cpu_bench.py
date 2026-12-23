"""Run from a Codex shell on Windows. This measures workers and never toggles the app."""
import ctypes
import json
import os
from pathlib import Path
import subprocess
import sys
import time


JOBS = 3
BATCHES = 600
FUNCTIONS = 128


def has_cap():
    # Query the innermost Windows job of this process. A hard cap uses both flags.
    info = (ctypes.c_uint32 * 2)()
    ok = ctypes.windll.kernel32.QueryInformationJobObject(None, 15, info, 8, None)
    return bool(ok and info[0] & 5 == 5 and info[1] > 0)


def compile_and_check(worker):
    source = "".join(
        f"def f{i}(x):\n    return (x + {i}) * (x - {i}) + {worker}\n"
        for i in range(FUNCTIONS)
    )
    capped = 0
    for x in range(BATCHES):
        scope = {}
        exec(compile(source, "<fixture>", "exec"), scope)
        for i in range(FUNCTIONS):
            if scope[f"f{i}"](x) != x * x - i * i + worker:
                raise RuntimeError("Incorrect result")
        scope.clear()
        if x % 10 == 0:
            capped += has_cap()
    return capped


def run():
    start = time.perf_counter()
    tasks = [
        subprocess.Popen(
            [sys.executable, "-B", "-S", str(Path(__file__).resolve()), str(i)],
            stdout=subprocess.PIPE,
        )
        for i in range(JOBS)
    ]
    results = [task.communicate()[0] for task in tasks]
    if any(task.returncode for task in tasks):
        raise RuntimeError("A worker failed")
    workers = [json.loads(data) for data in results]
    elapsed = max(w["finish"] for w in workers) - start
    cpu = sum(w["cpu"] for w in workers)
    return {
        "elapsed_s": elapsed,
        "cpu_s": cpu,
        "cpu_pct": 100 * cpu / (elapsed * os.cpu_count()),
        "workers_observed_capped": sum(w["capped"] > 0 for w in workers),
        "checks": JOBS * BATCHES * FUNCTIONS,
    }


if __name__ == "__main__":
    if sys.platform != "win32":
        raise SystemExit("Requires Windows")
    if len(sys.argv) == 1:
        print(json.dumps(run(), indent=2))
    else:
        observed = compile_and_check(int(sys.argv[1]))
        print(json.dumps(dict(finish=time.perf_counter(), cpu=time.process_time(), capped=observed)))
