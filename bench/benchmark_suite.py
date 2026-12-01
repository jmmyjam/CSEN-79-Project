"""Coordinate the alert-service benchmarks and generate plots from saved results.

The 'run' mode calls gen_alerts to create seeded W1–W3 command scripts at each
requested subscription count. It feeds the same script to the hand-built
baseline, the price BST alternative, and the topic tree alternative.
The C++ benchmark collects per-command counts (M1), replay timings (M2–M3),
and retained memory per element (M5). This script also compares the stress
workloads against W1 (M4) and saves CSVs, seeds, and machine/build details.

The 'plot' mode reads existing CSVs and writes M2/M3 charts without running
the workloads again.
"""
import argparse
import csv
import hashlib
import json
import os
import platform
import subprocess
import tempfile
from pathlib import Path

WORKLOADS = ("W1", "W2", "W3")
IMPLEMENTATIONS = ("main", "price-alt", "topics-alt")
SIZES = (1_000, 10_000, 100_000, 1_000_000)


def read_csv_rows(path):
    with path.open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def append_csv_rows(path, records):
    if not records:
        return
    fresh = not path.exists() or not path.stat().st_size
    with path.open("a", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(records[0]))
        if fresh:
            writer.writeheader()
        writer.writerows(records)


def find_executable(build, name):
    exe = build / (name + (".exe" if os.name == "nt" else ""))
    if not exe.is_file():
        raise SystemExit(f"Build {exe} first")
    return exe.resolve()


def read_build_info(build):
    cache = {}
    for line in (build / "CMakeCache.txt").read_text().splitlines():
        if ":" in line and "=" in line and not line.startswith(("#", "//")):
            key, value = line.split("=", 1)
            cache[key.split(":")[0]] = value
    if cache["CMAKE_BUILD_TYPE"].lower() != "release" or cache["SANITIZE"] != "OFF":
        raise SystemExit(f"Use a Release build without sanitizers: {build}")
    compiler = subprocess.check_output([cache["CMAKE_CXX_COMPILER"], "--version"], text=True)
    return {"compiler": compiler.splitlines()[0], "counters": cache["COUNTERS"],
            "release_flags": cache["CMAKE_CXX_FLAGS_RELEASE"], "path": str(build.resolve()), "compiler_path": cache["CMAKE_CXX_COMPILER"]}


def event_count(spec, subscription_count):
    # --events is a fixed count such as 1000, or n/10 for one event per ten
    # initial subscriptions.
    if spec.lower() == "n/10":
        return max(1, subscription_count // 10)
    return int(spec)


def run_suite(args):
    counter_executable = find_executable(args.count_build, "bench")
    timing_executable = find_executable(args.fast_build, "bench")
    generator_executable = find_executable(args.count_build, "gen_alerts")
    builds = [read_build_info(b) for b in (args.count_build, args.fast_build)]
    if [b["counters"] for b in builds] != ["ON", "OFF"]:
        raise SystemExit("Expected counted build first and counters-off build second")
    output_dir = args.output
    output_dir.mkdir(parents=True, exist_ok=True)
    for name in ("results.csv", "scaling.csv", "commands.csv", "memory.csv", "worst_case.csv", "machine.json"):
        path = output_dir / name
        if path.exists() and path.stat().st_size:
            raise SystemExit(f"{path} already contains results; choose a fresh --output")
    (output_dir / "machine.json").write_text(json.dumps({
        "platform": platform.platform(), "host": platform.node(),
        "architecture": platform.machine(), "logical_cpus": os.cpu_count(), "builds": builds,
        "seed": args.seed, "sizes": args.sizes, "inbox_capacity": 10}, indent=2))
    baseline_time_per_command = {}
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        script, detail = folder / "input.txt", folder / "detail.csv"
        # Standalone memory probe: keep its replacement allocator out of the app,
        # timing find_executable and kit CMake project. Use the timing build's compiler.
        project_root = Path(__file__).resolve().parents[1]
        memory_probe = folder / ("bench_memory.exe" if os.name == "nt" else "bench_memory")
        subprocess.run([builds[1]["compiler_path"], "-std=c++17", "-O2", "-Wall", "-Wextra",
                        "-DKIT_COUNTERS_ENABLED=0", "-DALERT_BENCH_MEMORY_PROBE",
                        "-I", project_root / "include",
                        project_root / "bench/bench.cpp", project_root / "src/parser.cpp", "-o", memory_probe], check=True)
        for subscription_count in args.sizes:
            for workload in WORKLOADS:
                print(f"{workload}, N={subscription_count:,}", flush=True)
                events = event_count(args.events, subscription_count)
                with script.open("wb") as stream:
                    subprocess.run([generator_executable, "--workload", workload, "--subs", str(subscription_count),
                                    "--events", str(events), "--seed", str(args.seed)],
                                   stdout=stream, check=True)
                workload_metadata = dict(workload=workload, subscriptions=subscription_count, events=events, seed=args.seed,
                            sha256=hashlib.sha256(script.read_bytes()).hexdigest())
                subprocess.run([memory_probe, script, detail], check=True)
                append_csv_rows(output_dir / "memory.csv", [dict(**workload_metadata, **r) for r in read_csv_rows(detail)])
                for implementation in IMPLEMENTATIONS:
                    subprocess.run([counter_executable, "count", script, workload, implementation, detail], check=True)
                    commands = read_csv_rows(detail)
                    command_count = sum(int(r["count"]) for r in commands)
                    if command_count != subscription_count + events:
                        raise RuntimeError("generated workload size differs from the requested size")
                    append_csv_rows(output_dir / "commands.csv", [dict(**workload_metadata, impl=implementation, **r) for r in commands])
                    totals = [str(sum(int(r[field]) for r in commands))
                              for field in ("comparisons", "visits", "allocations", "moves")]
                    raw = output_dir / "results.csv"
                    subprocess.run([timing_executable, "time", script, workload, implementation, raw, *totals], check=True)
                    row = read_csv_rows(raw)[-1]
                    row.update(workload_metadata)
                    row["visits_per_op"] = int(row["visits"]) / command_count
                    row["comparisons_per_op"] = int(row["comparisons"]) / command_count
                    append_csv_rows(output_dir / "scaling.csv", [row])
                    ns = float(row["ns_per_op"])
                    if workload == "W1":
                        baseline_time_per_command[implementation] = ns
                    else:
                        append_csv_rows(output_dir / "worst_case.csv", [dict(**workload_metadata, impl=implementation,
                            stress="hot topic" if workload == "W2" else "price storm",
                            ns_per_op=ns, ratio_to_W1=ns / baseline_time_per_command[implementation],
                            max_command_visits=max(int(r["max_visits"]) for r in commands))])


def plot_results(output_dir):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    data = read_csv_rows(output_dir / "scaling.csv")
    dest = output_dir / "plots"
    dest.mkdir(exist_ok=True)
    for metric, ylabel in (("ns_per_op", "Time (ns/command)"),
                           ("visits_per_op", "Instrumented node visits/command"),
                           ("comparisons_per_op", "Instrumented comparisons/command")):
        fig, ax = plt.subplots()
        for w in WORKLOADS:
            series = sorted((r for r in data if r["workload"] == w and r["impl"] == "main"),
                            key=lambda r: int(r["subscriptions"]))
            ax.loglog([int(r["subscriptions"]) for r in series],
                      [float(r[metric]) for r in series], marker="o", label=w)
        ax.set(xlabel="Initial subscriptions (N)", ylabel=ylabel, title="M2: Alert service scaling")
        ax.legend()
        fig.tight_layout()
        fig.savefig(dest / f"M2-{metric}.png")
        plt.close(fig)

    for alt, decision in (("price-alt", "Price BST vs std::set"), ("topics-alt", "Topic tree vs std::map")):
        fig, axes = plt.subplots(1, 3, figsize=(12, 4), sharey=True)
        for ax, w in zip(axes, WORKLOADS):
            for impl in ("main", alt):
                series = sorted((r for r in data if r["workload"] == w and r["impl"] == impl),
                                key=lambda r: int(r["subscriptions"]))
                ax.loglog([int(r["subscriptions"]) for r in series],
                          [float(r["ns_per_op"]) for r in series], marker="o", label=impl)
            ax.set(title=w, xlabel="Initial subscriptions (N)")
            ax.legend()
        axes[0].set_ylabel("Time (ns/command)")
        fig.suptitle("M3: " + decision)
        fig.tight_layout()
        fig.savefig(dest / f"M3-{alt}.png")
        plt.close(fig)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    collect = modes.add_parser("run")
    collect.add_argument("--count-build", type=Path, default=Path("build"))
    collect.add_argument("--fast-build", type=Path, default=Path("build-fast"))
    collect.add_argument("--output", type=Path, default=Path("results"))
    collect.add_argument("--seed", type=int, default=42)
    collect.add_argument("--sizes", type=int, nargs="+", default=SIZES)
    collect.add_argument("--events", default="1000",
                         help="events per workload: a fixed count (default 1000) or n/10")
    charts = modes.add_parser("plot")
    charts.add_argument("--output", type=Path, default=Path("results"))
    args = parser.parse_args()
    if args.mode == "plot":
        plot_results(args.output)
    else:
        if not all(n > 0 for n in args.sizes):
            parser.error("sizes must be positive")
        if args.events.lower() != "n/10" and not (args.events.isdigit() and int(args.events) > 0):
            parser.error("--events must be a positive number or n/10")
        run_suite(args)
