# Project 2: Subscription Alert Service

CSEN79, Team 4

# Project Overview

The Subscription Alert Service Project is designed to manage user subscriptions and deliver alerts based on published events, price thresholds, and scheduled delivery times. With our application, it uses hierarchical topics which allows users to subscribe either general or specific categories and allows users to receive notifications from both subscribed topics while preventing duplicate alerts.

A simulated clock allows users to advance time and trigger scheduled notifications without waiting in real time. Users can also manage their subscriptions, access their inboxes, and review their activity history. The project implements three data structures: a singly linked list, a binary search tree, and a hierarchical topic tree. The primary objective is to evaluate how different data structure implementations affect the efficiency of subscription management, event matching, and alert delivery.

## Team

| Team Member    | Role            | Responsibilities                                                       |
| -------------- | --------------- | ---------------------------------------------------------------------- |
| Jimmy Lee      | Structures Lead | Data structure implementation and interfaces                           |
| Sathvik Kumar  | App Lead        | Command parser and application logic                                   |
| Stepan Leontev | Benchmark Lead  | Workload generation, timing, and performance analysis                  |
| Sarah Gupte    | Quality Lead    | Unit tests, integration tests, sanitizer runs, README, and demo script |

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

Run the application using the provided sample input:

```sh
./build/app < samples/p2_demo.txt
```

The application supports four combinations of custom and STL-backed data structures:

```sh
./build/app --impl=main --topics=main < samples/p2_demo.txt
./build/app --impl=alt --topics=main < samples/p2_demo.txt
./build/app --impl=main --topics=alt < samples/p2_demo.txt
./build/app --impl=alt --topics=alt < samples/p2_demo.txt
```

The output is the same in every mode. Only the `STATS` counters differ.

| Flag                              | Meaning                                                                                      | Default |
| --------------------------------- | -------------------------------------------------------------------------------------------- | ------- |
| `--impl=main` or `--impl=alt`     | Price thresholds: hand-built `bst`, or `stl_bst` (`std::set`)                                | `main`  |
| `--topics=main` or `--topics=alt` | Topic matching: hand-built `topic_tree`, or `stl_topic_tree` (`std::map` keyed by full path) | `main`  |
| `--inbox K`                       | Max alerts kept in each user's inbox                                                         | 10      |
| `--quiet`                         | Suppress normal applications, print only `STATS` lines                                       | off     |

Commands: `SUB`, `UNSUB`, `PUB`, `PRICE`, `TICK`, `INBOX`, `HISTORY`, `STATS`.

\*\* Command syntax and expected output are documented in docs/OUTPUT_FORMAT.md

## Data Structures

| Hand-built structure | Used for                                                    | `--impl=alt` replaces it with       | Header location             |
| -------------------- | ----------------------------------------------------------- | ----------------------------------- | --------------------------- |
| Singly linked list   | Each topic's subscribers, inbox and history entries, and held publications (one batch per scheduled delivery) | (`std::list`) for memory comparison | `include/team/linked_list/` |
| Binary search tree   | Price thresholds                                            | (`std::set`) through --impl=alt     | `include/team/bst/`         |
| Topic tree           | Hierarchical subscription matching                          | (`std::map`) through --topics=alt   | `include/team/topic_tree/`  |

The STL alternative implementations for the binary search tree and topic tree are located in include/team/stl_bst.h and include/team/stl_topic_tree.h

The app also uses two standard library containers as indexes around these structures, which the assignment allows:

- `users_by_topic` (`std::unordered_map`): for each topic, a map from user to that user's node in the topic's subscriber list. SUB uses it to reject duplicates, and UNSUB uses it to find the node to delete without walking the list. The node is then removed in O(1) by copying the head's subscription into it and deleting the head node, since PUB does not depend on the order of a topic's subscribers.
- `held` (`std::map`): keyed by (due minute, subscription order), each entry is a linked list of the publications waiting for one scheduled delivery, in publish order. The keys are kept in the order TICK must fire deliveries, so TICK only touches deliveries that are due, and UNSUB cancels a subscription's held publications by erasing one key.

## Repository Layout

| Path               | What it is                                                            |
| ------------------ | --------------------------------------------------------------------- |
| `README.md`        | Build, run and usage instructions (root)                              |
| `CONTRIBUTIONS.md` | Each member's contribution statement (root)                           |
| `CMakeLists.txt`   | Build configuration (root)                                            |
| `include/team`     | Data structure and application headers                                |
| `src/`             | Application source                                                    |
| `tests/`           | Unit and application tests                                            |
| `tests/scripts/`   | Regression command scripts and expected outputs                       |
| `bench/`           | Benchmark program                                                     |
| `tools/`           | Workload generators                                                   |
| `results/`         | Supporting benchmark run: N/10 events, N up to 100,000, current code |
| `results-fixed/`   | Main benchmark results: 1,000 events at every N up to 1,000,000, current code |
| `logs/`            | Unit test, sanitizer, regression, and implementation comparison logs  |
| `samples/`         | Provided sample commands and expected outputs                         |
| `docs/`            | Output format and Design Decision Records                             |
| `demo/`            | Demo script                                                           |

## Testing

## Unit Tests:

Run all unit tests (build the project first):

```sh
cmake -S . -B build
cmake --build build --target tests -j
./build/tests
```

This is to save the results to a log file:

```sh
mkdir -p logs
./build/tests --out=logs/unit_tests.txt
```

The test suite covers:

- Linked list operations, memory management, and invariants

- Binary search tree operations and invariants

- Hierarchical topic tree operations

- Command parsing and input validation

- Subscription management and hierarchical matching

- Price thresholds and scheduled alert delivery

- Inbox capacity, chronological ordering, and history

- Quiet mode and statistics

## Regression Testing

Regression scripts compare actual application output against expected output based on docs/OUTPUT_FORMAT.md.

```sh
cmake --build build --target app -j

./build/app < tests/scripts/hierarchy.txt | diff -u tests/scripts/hierarchy.expected.txt -

./build/app < tests/scripts/price_schedule.txt | diff -u tests/scripts/price_schedule.expected.txt -

./build/app --inbox 2 < tests/scripts/inbox_history.txt | diff -u tests/scripts/inbox_history.expected.txt -

./build/app < samples/p2_demo.txt | grep -v '^STATS' | diff -u samples/p2_demo.expected.txt -

```

An empty diff indicates that the actual application output matches the expected output. Any differences indicate discrepancies that require problem solving.

## Sanitizer Testing

AddressSanitizer and UndefinedBehaviorSanitizer are used to detect memory errors and undefined behavior.

```sh
mkdir -p logs

cmake -S . -B build-asan -DSANITIZE=ON
cmake --build build-asan --target tests app -j

./build-asan/tests --out=logs/asan_tests.txt > logs/asan_tests_runtime.txt 2>&1

./build-asan/app --quiet < samples/p2_demo.txt > logs/asan_app.txt 2>&1
```

The sanitizer reports are stored in:

- logs/asan_tests.txt — unit test results under sanitizers.

- logs/asan_tests_runtime.txt — runtime diagnostics from sanitizer-enabled tests.

- logs/asan_app.txt — sanitizer-enabled application output and diagnostics.

## Workloads

| Workload | Description                                             |
| -------- | ------------------------------------------------------- |
| W1       | Realistic: topic popularity follows a Zipf curve        |
| W2       | Hot topic: half of all subscriptions on one topic       |
| W3       | Price storm: many thresholds on one item, price falling |

```sh
./build/gen_alerts --workload W1 --subs 100000 --events 10000 --seed 42 > w1.txt
./build/gen_alerts --workload W2 --subs 100000 --events 10000 --seed 42 > w2.txt
./build/gen_alerts --workload W3 --subs 100000 --events 10000 --seed 42 > w3.txt
```

## Benchmarks (M1–M5)

The committed results in `results-fixed/` were produced with the commands below. Record the
team's DDR predictions **before** collecting new data. From the repository root, use CMake, a C++17 GCC/Clang toolchain, and Python 3.8+.
Build only the targets needed for the benchmarks:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCOUNTERS=ON -DSANITIZE=OFF
cmake --build build --target bench gen_alerts -j
cmake -S . -B build-fast -DCMAKE_BUILD_TYPE=Release -DCOUNTERS=OFF -DSANITIZE=OFF
cmake --build build-fast --target bench -j
```

When ready to **take measurements**, run the following on the measurement machine.
List the measurement machine in your report. The second command requires Matplotlib.
It reads the saved measurements without replaying the workload.

```sh
python3 bench/benchmark_suite.py run --seed 42 --output results-fixed
python3 bench/benchmark_suite.py plot --output results-fixed
```

The supporting N/10 run in `results/` was produced with:

```sh
python3 bench/benchmark_suite.py run --seed 42 --events n/10 --sizes 1000 10000 100000 --output results
python3 bench/benchmark_suite.py plot --output results
```

`--events` sets the number of events in each generated workload: a fixed count (default 1000)
or `n/10`. The suite refuses to write into a folder that already holds results, so use a fresh
`--output` folder for a new run.

Measurement machine for both folders (also recorded in each folder's `machine.json`):
MacBook Pro, Apple silicon (arm64), 10 logical CPUs, macOS 26.5.2, Apple clang 21.0.0, `-O2`.

The default matrix uses W1 (Zipf), W2 (hot topic), and W3 (price storm) at
N = 1,000, 10,000, 100,000 and 1,000,000 initial subscriptions, plus 1,000 events at every size
(the default `--events 1000`), so that only N changes between sizes. With N/10 events the number
of alerts grows roughly with N squared (N/10 PUBs, each reaching a share of N subscribers), and
HISTORY must keep every alert, so N = 1,000,000 needs far more memory than the measurement machine
has. The N/10 run therefore stops at N = 100,000 and is kept in `results/` as supporting data.
The same generated command file is used for every variant of a given cell.
`gen_alerts` writes commands using the syntax in `docs/OUTPUT_FORMAT.md`.
The C++ harness uses the application parser and rejects malformed workload lines before
replay. To check a generated file without collecting metrics, run
`./build/bench validate workload.txt`. Benchmark replays use quiet mode and write
measurement CSVs separately from application output.
The suite records the seed, SHA-256, machine, compiler, and flags, then releases the temporary scripts.
Use `--sizes 1000` for a later pilot. Use `--output DIRECTORY` on both commands for a separate
run.

- **M1** — `results-fixed/commands.csv` contains counts, mean and maximum comparisons and visits
  per observed command type, plus allocations and moves. Counters are sampled around each
  command in a separate replay. Visits include explicit app traversals of linked-list nodes.
  Counts describe instrumented operations; STL internals do not expose comparison counts.
- **M2** — `results-fixed/results.csv` is the kit CSV: its `n` is the actual number of replayed
  commands used to calculate ns/command. `scaling.csv` adds the subscription count used
  on the plot axis, input identity and counts per command. Timings use a fresh quiet service,
  pre-parsed commands, one discarded warm-up, then the median of five steady-clock replays.
  Building and destroying the service, collecting counters, and writing output are untimed.
- **M3** — On each identical input the baseline uses both hand-built trees. `price-alt`
  changes only the price BST to the set wrapper, and `topics-alt` changes only the topic
  tree to the map wrapper. The plot command writes labeled M2 and M3 PNGs under `results-fixed/plots/`.
- **M4** — `worst_case.csv` compares W2 and W3 to W1 at the same N and implementation.
  W2 concentrates subscribers on one topic; W3 concentrates thresholds on one item and
  repeatedly changes its price. Use the observed ratios and M1 command maxima to explain
  which stressor hurts the chosen structure most; either stressor can be faster than W1.
- **M5** — `memory.csv` records retained bytes, elements and bytes/element after the
  generated initial SUB phase for each workload. An isolated allocation-counting executable
  built from the memory-probe section of `bench/bench.cpp` populates each structure with that workload's data. It includes the container object,
  allocated nodes/links, attached records and owned strings; allocator metadata, unused OS
  pages, the parsed input, and measurement bookkeeping are excluded. The denominators
  are price watches (BST vs set), named topics including attached subscribers (tree vs map),
  and subscriptions (linked list vs std::list). Empty structures have a blank ratio.
  This is retained structure storage, not peak process memory.

## Demo

The demo script is located at demo/demo_script.txt

```sh
./build/app --impl=main --topics=main < demo/demo_script.txt
./build/app --impl=alt --topics=alt < demo/demo_script.txt
```

The demonstration illustrates hierarchical subscription matching, duplicate alert prevention, price threshold crossings, daily and recurring scheduled deliveries, unsubscribe behavior, inbox and history records, and operation statistics.
