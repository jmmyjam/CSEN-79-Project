# Project 2: Subscription Alert Service
CSEN79, Team 2

# Project Overview

The Subscription Alert Service Project is designed to manage user subscriptions and deliver alerts based on published events, price thresholds, and scheduled delivery times. With our application, it uses hierarchical topics which allows users to subscribe either general or specific categories and allows users to receive notifications from both subscribed topics while preventing duplicate alerts.

A simulated clock allows users to advance time and trigger scheduled notifications without waiting in real time. Users can also manage their subscriptions, access their inboxes, and review their activity history. The project implements three data structures: a singly linked list, a binary search tree, and a hierarchical topic tree. The primary objective is to evaluate how different data structure implementations affect the efficiency of subscription management, event matching, and alert delivery. 

## Team

| Team Member | Role | Responsibilities |
| --- | --- | --- |
| Jimmy Lee | Structures Lead | Data structure implementation and interfaces |
| Sathvik Kumar | App Lead | Command parser and application logic |
| Stepan Leontev | Benchmark Lead | Workload generation, timing, and performance analysis |
| Sarah Gupte | Quality Lead | Unit tests, integration tests, sanitizer runs, README, and demo script |

## Build

Requires a C++17 compiler and CMake 3.16 or later, runs from the repository root.

### Standard Build

Compiles the optimized program with operation counters on. Use this to run the app and tests.

```sh
cmake -S . -B build
cmake --build build -j
```

### Sanitizer Build

Adds AddressSanitizer and UndefinedBehaviorSanitizer, which catch memory errors and undefined behavior that normal tests can miss.

```sh
cmake -S . -B build-asan -DSANITIZE=ON
cmake --build build-asan -j
```

### Counters-off Build

Removes operation counting so that its overhead doesn't affect timing measurements.

```sh
cmake -S . -B build-fast -DCOUNTERS=OFF
cmake --build build-fast -j
```

## Run

```sh
./build/app < samples/p2_demo.txt
```

To choose which data structures the app uses:

```sh
./build/app --impl=main < samples/p2_demo.txt
./build/app --impl=alt  < samples/p2_demo.txt
```

| Flag | Meaning | Default |
| --- | --- | --- |
| `--impl=main` or `--impl=alt` | Choose the core structures | `main` |
| `--inbox K` | Alerts kept in each user's inbox | 10 |
| `--quiet` | Print only `STATS` lines | off |

Commands: `SUB`, `UNSUB`, `PUB`, `PRICE`, `TICK`, `INBOX`, `HISTORY`, `STATS`.

## Data Structures 

| Hand-built structure | Used for | `--impl=alt` replaces it with | Header location |
| --- | --- | --- | --- |
| Singly linked list | Subscriptions, alerts, pending events and topic subscribers | [TODO] | `include/team/linked_list/` |
| Binary search tree | Price thresholds | [TODO] located in `include/team/stl_bst.h` | `include/team/bst/` |
| Topic tree | Hierarchical subscription matching | [TODO] located in `include/team/stl_topic_tree.h` | `include/team/topic_tree/` |

## Repository Layout

| Path | What it is |
| --- | --- |
| `README.md` | Build, run and usage instructions (root) |
| `CONTRIBUTIONS.md` | Each member's contribution statement (root) |
| `CMakeLists.txt` | Build configuration (root) |
| `include/team` | Data structure and application headers |
| `src/` | Application source |
| `tests/` | Unit and integration tests |
| `bench/` | Benchmark program |
| `tools/` | Workload generators |
| `results/` | Benchmark CSV and plots |
| `logs/` | Sanitizer logs |
| `docs/` | Output format and Design Decision Records |
| `demo/` | Demo script |

## Test

Run all unit tests (build the project first):

```sh
./build/tests
```

To run one test file:

```sh
./build/tests --source-file="*test_bst.cpp"
```

Check the sample output (no `diff` output means a match):

```sh
./build/app < samples/p2_demo.txt | grep -v '^STATS' | diff - samples/p2_demo.expected.txt
```

Check that both implementations give the same output:

```sh
./build/app --impl=main < samples/p2_demo.txt | grep -v '^STATS' > main_out.txt
./build/app --impl=alt  < samples/p2_demo.txt | grep -v '^STATS' > alt_out.txt
diff main_out.txt alt_out.txt
```

## Memory check

Runs the tests and app with AddressSanitizer and UndefinedBehaviorSanitizer and saves the logs.

```sh
cmake -S . -B build-asan -DSANITIZE=ON
cmake --build build-asan -j
mkdir -p logs
./build-asan/tests > logs/asan_tests.txt 2>&1
./build-asan/app --impl=main < samples/p2_demo.txt > logs/asan_app_main.txt 2>&1
./build-asan/app --impl=alt  < samples/p2_demo.txt > logs/asan_app_alt.txt 2>&1
```

## Workloads

| Workload | Description |
| --- | --- |
| W1 | Realistic: topic popularity follows a Zipf curve |
| W2 | Hot topic: half of all subscriptions on one topic |
| W3 | Price storm: many thresholds on one item, price falling |

```sh
./build/gen_alerts --workload W1 --subs 100000 --events 10000 --seed 42 > w1.txt
./build/gen_alerts --workload W2 --subs 100000 --events 10000 --seed 42 > w2.txt
./build/gen_alerts --workload W3 --subs 100000 --events 10000 --seed 42 > w3.txt
```

Sizes and seeds used for the reported results: [TODO]

## Benchmarks

Operation counts come from `build`. Timings use a build with counters off:

```sh
cmake -S . -B build-fast -DCOUNTERS=OFF
cmake --build build-fast -j
[TODO: exact benchmark command]
```

- Timings are the median of 5 runs, with input loaded before timing and no printing.
- Raw results: `results/results.csv`
- Plots: `results/plots/`
- Machine: SCU ECC

## Demo

```sh
./build/app --impl=main < demo/demo.txt
./build/app --impl=alt  < demo/demo.txt
```
