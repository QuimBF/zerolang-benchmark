#!/usr/bin/env python3
"""Run the benchmark on one core and record what else the machine was doing.

Usage: bench/run.py native|docker [--force]

Writes results/<mode>.md (the table) and results/<mode>-load.json (the load
report). Exits 3 if the run was disturbed, so a noisy run is never mistaken for
a clean one. --force skips the idle check before the run, not the final verdict.
"""
import json, os, pathlib, subprocess, sys, time

CORE = 2
IMAGE = "zerolang-bench"
# Limits for a clean run. A desktop session idles at a few percent of CPU and GPU.
MAX_OTHER_CPU = 15.0   # mean % busy over all CPUs except the benchmark core
MAX_SIBLING = 10.0     # mean % busy of the SMT sibling, which shares the core
MAX_GPU = 30.0         # mean % GPU utilisation
MAX_WAIT = 1.0         # % of the run the benchmark was ready but not on the CPU

ROOT = pathlib.Path(__file__).resolve().parent.parent


def cpu_list(text):
    out = set()
    for part in text.strip().split(","):
        a, _, b = part.partition("-")
        out.update(range(int(a), int(b or a) + 1))
    return out


def cpu_times():
    """{cpu: (busy, total)} in jiffies."""
    out = {}
    for line in open("/proc/stat"):
        name, *rest = line.split()
        if name.startswith("cpu") and name != "cpu":
            v = list(map(int, rest[:8]))  # guest time is already inside user
            out[int(name[3:])] = (sum(v) - v[3] - v[4], sum(v))
    return out


def busy(a, b, cpus):
    total = sum(b[c][1] - a[c][1] for c in cpus)
    return 100 * sum(b[c][0] - a[c][0] for c in cpus) / total if total else 0.0


def gpu_start():
    try:
        return subprocess.Popen(
            ["nvidia-smi", "--query-gpu=utilization.gpu", "--format=csv,noheader,nounits", "-l", "1"],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    except FileNotFoundError:
        return None


def gpu_stop(p):
    if not p:
        return []
    p.terminate()
    return [float(x) for x in p.communicate()[0].split() if x.replace(".", "").isdigit()]


def bench_pids():
    out = []
    for p in pathlib.Path("/proc").glob("[0-9]*/comm"):
        try:
            if p.read_text().strip() == "bench":
                out.append(int(p.parent.name))
        except OSError:
            pass  # process ended while scanning
    return out


def stats(xs):
    return {"mean": round(sum(xs) / len(xs), 2), "max": round(max(xs), 2)} if xs else None


def over(stat, limit):
    return stat is not None and stat["mean"] > limit


def main():
    args = sys.argv[1:]
    if not args or args[0] not in ("native", "docker") or args[1:] not in ([], ["--force"]):
        sys.exit(__doc__)
    mode, force = args[0], "--force" in args
    if bench_pids():
        sys.exit("another benchmark is running")
    siblings = cpu_list(open(f"/sys/devices/system/cpu/cpu{CORE}/topology/thread_siblings_list").read()) - {CORE}
    every = set(cpu_times())
    others = every - {CORE}
    # Keep this monitor, and the nvidia-smi it starts, off the benchmark's physical core.
    os.sched_setaffinity(0, every - siblings - {CORE})

    gpu, a = gpu_start(), cpu_times()
    time.sleep(5)
    idle_cpu, idle_gpu = busy(a, cpu_times(), every), stats(gpu_stop(gpu))
    print(f"before: CPU {idle_cpu:.1f}%, GPU {idle_gpu}", file=sys.stderr)
    if not force and (idle_cpu > MAX_OTHER_CPU or over(idle_gpu, MAX_GPU)):
        sys.exit("machine is busy; close other programs or pass --force")

    if mode == "native":
        cmd = ["taskset", "-c", str(CORE), "build/bench", "build"]
    else:
        cmd = ["docker", "run", "--rm", "--network", "none", "--cpuset-cpus", str(CORE),
               "--memory", "4g", "--memory-swap", "4g", IMAGE]
    results = ROOT / "results"
    results.mkdir(exist_ok=True)
    table = results / f"{mode}.md"
    gpu = gpu_start()
    other, sibling, wait_ns, run_ns = [], [], 0, 0
    with open(table, "w") as out:
        start = time.monotonic()
        proc, prev = subprocess.Popen(cmd, stdout=out, cwd=ROOT), cpu_times()
        while proc.poll() is None:
            time.sleep(1)
            cur = cpu_times()
            other.append(busy(prev, cur, others))
            sibling.append(busy(prev, cur, siblings) if siblings else 0.0)
            prev = cur
            for pid in bench_pids():
                try:  # on-CPU ns, ns spent runnable but waiting, timeslices
                    run_ns, wait_ns = map(int, open(f"/proc/{pid}/schedstat").read().split()[:2])
                except OSError:
                    pass
        wall = time.monotonic() - start
    gpu_samples = gpu_stop(gpu)
    if proc.returncode:
        sys.exit(f"benchmark failed with exit code {proc.returncode}")

    report = {
        "mode": mode, "core": CORE, "smt_sibling": sorted(siblings), "wall_s": round(wall, 1),
        "samples": len(other), "other_cpus_pct": stats(other), "sibling_pct": stats(sibling),
        "gpu_pct": stats(gpu_samples),
        "bench_on_cpu_s": round(run_ns / 1e9, 1),
        "bench_wait_pct": round(100 * wait_ns / 1e9 / wall, 3),
    }
    problems = []
    if not run_ns:
        problems.append("benchmark process was never sampled")
    if over(report["other_cpus_pct"], MAX_OTHER_CPU):
        problems.append("other CPUs busy")
    if over(report["sibling_pct"], MAX_SIBLING):
        problems.append("SMT sibling busy")
    if over(report["gpu_pct"], MAX_GPU):
        problems.append("GPU busy")
    if report["bench_wait_pct"] > MAX_WAIT:
        problems.append("benchmark had to wait for its core")
    report["verdict"] = "clean" if not problems else "disturbed: " + ", ".join(problems)
    (results / f"{mode}-load.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2), file=sys.stderr)
    sys.exit(3 if problems else 0)


if __name__ == "__main__":
    main()
