# Project 2: Subscription Alert Service
CSEN79, Team 2
Jimmy, Sathvik, Stepan, Sarah

# Project Overview

The Subscription Alert Service Project is designed to manage user subscriptions and deliver alerts based on published events, price thresholds, and scheduled delivery times. With our application, it uses hierarchical topics which allows users to subscribe either general or specific categories and allows users to receive notifications from both subscribed topics while preventing duplicate alerts.

A simulated clock allows users to advance time and trigger scheduled notifications without waiting in real time. Users can also manage their subscriptions, access their inboxes, and review their activity history. The project implements three data structures: a singly linked list, a binary search tree, and a hierarchical topic tree. The primary objective is to evaluate how different data structure implementations affect the efficiency of subscription management, event matching, and alert delivery. 

## Team Members and Responsibilities

| Team Member | Role | Responsibilities |
| --- | --- | --- |
| Jimmy Lee | Structures Lead | Data structure implementation and interfaces |
| Sathvik Kumar | App Lead | Command parser and application logic |
| Stepan Leontev | Benchmark Lead | Workload generation, timing, and performance analysis |
| Sarah Gupte | Quality Lead | Unit tests, integration tests, sanitizer runs, README, and demo script |

## Application Features

The application is designed to support:

- Hierarchical topic subscriptions
- Subscription creation, replacement, and removal
- Immediate event notifications
- Duplicate alert prevention
- One-time price threshold notifications
- Daily and recurring scheduled notifications
- Simulated clock advancement
- User inbox and activity history
- Data structure operation counters
- Alternative data structure implementations

## Data Structures Used:

### Singly Linked List

The singly linked list is a linear data structure that stores elements in dynamically allocated nodes connected through pointers.

The linked list supports functions such as:

- Element insertion and removal
- Sequential searching and traversal
- Head and tail access
- Deep copying and assignment
- Dynamic memory management
- Operation counting

The linked list is used to manage collections of subscriptions, alerts, and application records.

Implementation: `include/team/linked_list/`

### Binary Search Tree (BST)

The binary search tree is a tree structure that maintains elements according to their ordering.

The BST supports functions such as:

- Element insertion and removal
- Searching for existing elements
- Maximum element retrieval and removal
- Duplicate prevention
- Tree height and size calculations
- Operation counting

The BST provides an ordered storage structure for evaluating insertion, removal, and search performance against an alternative STL-based implementation.

Implementation: `include/team/bst/`

### Hierarchical Topic Tree

The topic tree is a tree structure that represents hierarchical subscription paths. Each topic node contains a topic name, a collection of child topics, and a collection of subscribers.

The topic tree supports functions such as:

- Hierarchical topic creation
- Topic searching
- Parent-to-child path traversal
- Subscriber collection management
- Operation counting

The topic tree is designed to support hierarchical subscription matching and reduce unnecessary searches through unrelated topics.

Implementation: `include/team/topic_tree/`



## Repository Structure

| Path | What is it |
| --- | --- |
| `CMakeLists.txt` | Build configuration for the application, tests, benchmarks, and workload generators |
| `bench/bench.cpp` | Performance benchmarking implementation |
| `docs/OUTPUT_FORMAT.md` | Required application command and output format |
| `include/kit/counters.h` | Operation counter utilities and `KIT_COUNT` macros |
| `include/kit/bench.h` | Timing, input loading, and CSV result utilities |
| `include/team/linked_list/` | Hand-built singly linked list implementation |
| `include/team/bst/` | Hand-built binary search tree implementation |
| `include/team/topic_tree/` | Hand-built hierarchical topic tree implementation |
| `include/team/app.h` | Subscription Alert Service declarations |
| `include/team/parser.h` | Command parser declarations and input validation utilities |
| `include/team/stl_bst.h` | STL-based alternative to the binary search tree |
| `include/team/stl_topic_tree.h` | STL-based alternative to the topic tree |
| `results/results.csv` | Performance benchmark results in CSV format |
| `samples/` | Sample command script and expected application output |
| `src/` | Main application, alert service, and command parser implementations |
| `tests/` | Automated unit and integration tests |
| `third_party/doctest/` | Doctest single-header testing framework |
| `tools/` | Workload generation utilities, including `gen_alerts` for workloads W1–W3 |


## Build:

### Requirements

- C++17-compatible compiler (GCC or Clang)
- CMake version 3.16 or later

### Standard Build

From the root directory of the repository, configure and build the Subscription Alert Service:

```sh
cmake -S . -B build
cmake --build build -j
```

The default configuration uses Release mode with `-O2` optimization and enabled operation counters.

Run the automated test suite:

```sh
./build/tests
```

Run the Subscription Alert Service using the provided sample command script:

```sh
./build/app < samples/p2_demo.txt
```

### Debug Build

A Debug build can be used during development and testing to help identify implementation errors.

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --target tests
./build-debug/tests
```

### Sanitizer Build

AddressSanitizer and UndefinedBehaviorSanitizer are used to detect memory errors and undefined behavior in the custom data structures and application.

```sh
CXX=clang++ cmake -S . -B build-asan -DSANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan -j
```

Run the automated tests and sample application:

```sh
./build-asan/tests
./build-asan/app < samples/p2_demo.txt
```

The sanitizer output will be recorded and submitted as evidence of memory safety after successful verification.

### Performance Build

To measure execution time without operation counter overhead, configure a Release build with counters disabled:

```sh
cmake -S . -B build-fast -DCMAKE_BUILD_TYPE=Release -DCOUNTERS=OFF
cmake --build build-fast -j
```

This configuration is used for timing comparisons between the different data structures and their STL-based alternatives.




## Workload Generation

The Subscription Alert Service uses the provided `gen_alerts`
workload generator to create reproducible input files for
performance benchmarking and scalability testing.

### Workload Types

| Workload | Description |
| --- | --- |
| W1 - Realistic | Topic popularity follows a Zipf distribution |
| W2 - Hot Topic | Half of all subscribers follow a single topic |
| W3 - Price Storm | A large number of price thresholds are registered for one item, followed by decreasing prices |

### Generate Workloads

```sh
./build/gen_alerts --workload W1 --subs 100000 --events 10000 --seed 42 > w1.txt
./build/gen_alerts --workload W2 --subs 100000 --events 10000 --seed 42 > w2.txt
./build/gen_alerts --workload W3 --subs 100000 --events 10000 --seed 42 > w3.txt
```

The generated workload files can be processed by the application:

```sh
./build/app < w1.txt
./build/app < w2.txt
./build/app < w3.txt
```

Using identical workload parameters and random seeds ensures
reproducible input for comparing hand-built data structures
against their STL-based alternatives.

The workload generator is located in `tools/`. The final
workload parameters and seeds used during benchmarking will
be recorded alongside the benchmark results in `results/`.





## Check correctness

```
./build/app < samples/p1_demo.txt | grep -v '^STATS' | diff - samples/p1_demo.expected.txt
```

No output means your app matches. The instructor will run hidden scripts the same way, so
follow `docs/OUTPUT_FORMAT.md` exactly.

## Count and time

Give each hand-built structure a `kit::Counters` member and bump it where the work happens:

```cpp
#include "kit/counters.h"

class MyStructure {
public:
    const kit::Counters& stats() const { return stats_; }
    void reset_stats() { stats_.reset(); }
    // ...
private:
    kit::Counters stats_;
};

// inside a method:
KIT_COUNT(stats_, comparisons);
KIT_COUNT_N(stats_, visits, 1);
KIT_COUNT_EXTRA(stats_, "resizes");   // anything specific to your structure
```

Time a whole replay and append one CSV row per measurement:

```cpp
#include "kit/bench.h"

auto lines = kit::read_lines("w1_100k.txt");      // load BEFORE timing
kit::Counters total;
const int runs = 5;
double ns = kit::median_ns(runs,
    [&] { /* untimed: build a fresh app in --quiet mode */ },
    [&] { /* timed: feed every line to the app */ },
    [&] { /* untimed: add the app's counters into total */ });
// total holds counters summed over the runs; store one run's worth.
kit::Counters per_run;
per_run.comparisons = total.comparisons / runs;
// ... same for the other fields you use
kit::CsvWriter csv("results.csv");
csv.row({"team7", "orderbook", "W1", "main", lines.size(), "replay", runs, ns, per_run});
```

Every row records the build flags, so a debug-build timing is easy to spot. Plot from
`results.csv` with any tool you like.
