// Benchmark replay, command validation, and the isolated memory probe.
// Compile with ALERT_BENCH_MEMORY_PROBE for the M5 executable. The normal
// benchmark must use the system allocator so M5 tracking cannot affect timing.
#include "team/app.h"
#include "team/parser.h"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <utility>
#include <vector>

#ifdef ALERT_BENCH_MEMORY_PROBE
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <list>
#include <new>
#else
#include "kit/bench.h"

#include <array>
#include <memory>
#endif

using namespace alert_service;

namespace
{
    // Parse once outside the timer. Refuse malformed input rather than reporting a
    // deceptively fast replay of skipped commands. Generated workloads contain no STATS.
    std::vector<Command> load_workload(const std::string &path)
    {
        std::ifstream input(path);
        if (!input)
            throw std::runtime_error("cannot open " + path);
        std::vector<Command> commands;
        std::string line;
        size_t line_number = 0;
        while (std::getline(input, line))
        {
            ++line_number;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.find_first_not_of(" \t") == std::string::npos || line.front() == '#')
                continue;
            auto command = parse_command(line);
            if (command.type == CommandType::INVALID || command.type == CommandType::UNKNOWN ||
                command.type == CommandType::STATS)
                throw std::runtime_error("invalid benchmark command at line " + std::to_string(line_number));
            commands.push_back(std::move(command));
        }
        if (input.bad() || commands.empty())
            throw std::runtime_error("unreadable or empty workload");
        return commands;
    }
}

#ifdef ALERT_BENCH_MEMORY_PROBE
namespace
{
    struct alignas(std::max_align_t) AllocationHeader
    {
        std::size_t bytes;
    };
    std::size_t live_allocation_bytes = 0;
    void *allocate_tracked_bytes(std::size_t bytes)
    {
        if (bytes > std::numeric_limits<std::size_t>::max() - sizeof(AllocationHeader))
            throw std::bad_alloc();
        auto *allocation = static_cast<AllocationHeader *>(std::malloc(sizeof(AllocationHeader) + bytes));
        if (!allocation)
            throw std::bad_alloc();
        new (allocation) AllocationHeader{bytes};
        live_allocation_bytes += bytes;
        return allocation + 1;
    }
    void release_tracked_bytes(void *ptr) noexcept
    {
        if (!ptr)
            return;
        auto *allocation = static_cast<AllocationHeader *>(ptr) - 1;
        live_allocation_bytes -= allocation->bytes;
        std::free(allocation);
    }
}
void *operator new(std::size_t n) { return allocate_tracked_bytes(n); }
void *operator new[](std::size_t n) { return allocate_tracked_bytes(n); }
void operator delete(void *allocation) noexcept { release_tracked_bytes(allocation); }
void operator delete[](void *allocation) noexcept { release_tracked_bytes(allocation); }
void operator delete(void *allocation, std::size_t) noexcept { release_tracked_bytes(allocation); }
void operator delete[](void *allocation, std::size_t) noexcept { release_tracked_bytes(allocation); }

namespace
{
    // Snapshot after loading the generator's initial SUB phase. Include embedded
    // container size, root, nodes, links, subscriber copies and owned string buffers.
    // Input, temporary copies, allocator headers and OS page rounding are excluded.
    template <class Container, class Populate>
    void write_memory_metrics(std::ostream &csv, const char *structure, const char *implementation, Populate populate)
    {
        const auto baseline = live_allocation_bytes;
        Container container;
        const auto element_count = populate(container);
        const auto bytes = sizeof(Container) + live_allocation_bytes - baseline;
        csv << structure << ',' << implementation << ',' << element_count << ',' << bytes << ',';
        if (element_count)
            csv << std::setprecision(12) << double(bytes) / element_count;
        csv << '\n';
    }
}

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::cerr << "usage: bench_memory INPUT OUTPUT.csv\n";
        return 2;
    }
    try
    {
        if (KIT_COUNTERS_ENABLED)
            throw std::runtime_error("use the COUNTERS=OFF build for M5");
        const auto commands = load_workload(argv[1]);
        std::vector<Subscription> initial_subscriptions;
        for (const auto &command : commands)
        {
            if (command.type != CommandType::SUB)
                break;
            Subscription subscription;
            subscription.user = command.user;
            subscription.topic = command.topic;
            subscription.schedule_type = command.option;
            subscription.schedule_value = command.typed;
            subscription.has_price_threshold = command.option == "below";
            subscription.threshold_cents = command.price_cents;
            subscription.schedule_order = static_cast<long long>(initial_subscriptions.size());
            initial_subscriptions.push_back(std::move(subscription));
        }
        if (initial_subscriptions.empty())
            throw std::runtime_error("expected initial SUB phase");
        std::ofstream csv(argv[2]);
        csv.exceptions(std::ios::failbit | std::ios::badbit);
        csv << "structure,implementation,elements,retained_bytes,bytes_per_element\n";
        auto populate_price_index = [&](auto &tree)
        {
            for (const auto &subscription : initial_subscriptions)
            {
                if (subscription.has_price_threshold)
                    tree.insert({subscription.topic, subscription.threshold_cents,
                                 subscription.schedule_order, subscription.user});
            }
            return tree.size();
        };
        auto populate_topic_index = [&](auto &tree)
        {
            for (const auto &subscription : initial_subscriptions)
                tree.find_or_create(subscription.topic)->subscribers().head_insert(subscription);
            return tree.size(); // Named topic nodes; includes all attached subscriber lists in bytes.
        };
        write_memory_metrics<bst<PriceWatch>>(csv, "price_watch", "bst", populate_price_index);
        write_memory_metrics<stl_bst<PriceWatch>>(csv, "price_watch", "std_set", populate_price_index);
        write_memory_metrics<topic_tree<Subscription>>(csv, "topic", "topic_tree", populate_topic_index);
        write_memory_metrics<stl_topic_tree<Subscription>>(csv, "topic", "std_map", populate_topic_index);
        write_memory_metrics<linked_list<Subscription>>(csv, "subscription", "linked_list", [&](auto &list)
                                                        {
            for (const auto &subscription : initial_subscriptions) list.head_insert(subscription);
            return list.length(); });
        write_memory_metrics<std::list<Subscription>>(csv, "subscription", "std_list", [&](auto &list)
                                                      {
            for (const auto &subscription : initial_subscriptions) list.push_front(subscription);
            return list.size(); });
        csv.close();
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

#else
namespace
{
    void execute_command(AlertService &service, const Command &command)
    {
        switch (command.type)
        {
        case CommandType::SUB:
            service.subscribe(command.user, command.topic, command.option, command.typed,
                              command.price_cents, command.at_minute, command.every_hours);
            break;
        case CommandType::UNSUB:
            service.unsubscribe(command.user, command.topic);
            break;
        case CommandType::PUB:
            service.publish(command.topic, command.message);
            break;
        case CommandType::PRICE:
            service.set_price(command.topic, command.price_cents);
            break;
        case CommandType::TICK:
            service.tick(command.tick_minutes);
            break;
        case CommandType::INBOX:
            service.print_inbox(command.user, command.has_count, command.count);
            break;
        case CommandType::HISTORY:
            service.print_history(command.user, command.has_count, command.count);
            break;
        default:
            throw std::logic_error("unexpected command");
        }
    }

    struct OperationTotals
    {
        std::uint64_t comparisons{}, visits{}, allocations{}, moves{};
        void add(const kit::Counters &counters)
        {
            comparisons += counters.comparisons;
            visits += counters.visits;
            allocations += counters.allocations;
            moves += counters.moves;
        }
    };

    // Counters are static per template specialization. Include internal path,
    // subscriber, range-result and BST traversal lists exactly once.
    OperationTotals read_operation_totals()
    {
        OperationTotals totals;
        totals.add(bst<PriceWatch>::get_counters());
        totals.add(stl_bst<PriceWatch>::get_counters());
        totals.add(topic_tree<Subscription>::get_counters());
        totals.add(stl_topic_tree<Subscription>::get_counters());
        totals.add(linked_list<Subscription>::get_counters());
        totals.add(linked_list<std::string>::get_counters());
        totals.add(linked_list<PendingEvent>::get_counters());
        totals.add(linked_list<PriceWatch>::get_counters());
        totals.add(linked_list<topic_node<Subscription> *>::get_counters());
        totals.add(linked_list<const binary_tree_node<PriceWatch> *>::get_counters());
        return totals;
    }

    void write_command_metrics(AlertService &service, const std::vector<Command> &commands, const char *csv_path)
    {
        struct CommandMetrics
        {
            std::uint64_t command_count{}, max_comparisons{}, max_visits{};
            OperationTotals sum;
        };
        const std::array<const char *, 7> command_names{"SUB", "UNSUB", "PUB", "PRICE", "TICK", "INBOX", "HISTORY"};
        std::array<CommandMetrics, 7> metrics_by_command{};
        OperationTotals previous_totals = read_operation_totals(); // Exclude service construction and destruction.
        for (const auto &command : commands)
        {
            execute_command(service, command);
            const OperationTotals current_totals = read_operation_totals();
            auto &metrics = metrics_by_command.at(static_cast<size_t>(command.type));
            const auto comparisons = current_totals.comparisons - previous_totals.comparisons;
            const auto visits = current_totals.visits - previous_totals.visits;
            ++metrics.command_count;
            metrics.sum.comparisons += comparisons;
            metrics.sum.visits += visits;
            metrics.sum.allocations += current_totals.allocations - previous_totals.allocations;
            metrics.sum.moves += current_totals.moves - previous_totals.moves;
            metrics.max_comparisons = std::max(metrics.max_comparisons, comparisons);
            metrics.max_visits = std::max(metrics.max_visits, visits);
            previous_totals = current_totals;
        }
        std::ofstream csv(csv_path);
        csv.exceptions(std::ios::badbit | std::ios::failbit);
        csv << "command,count,comparisons,visits,allocations,moves,avg_comparisons,max_comparisons,avg_visits,max_visits\n";
        for (size_t i = 0; i < metrics_by_command.size(); ++i)
        {
            const auto &metrics = metrics_by_command[i];
            if (!metrics.command_count)
                continue; // No observation means no average or maximum.
            csv << command_names[i] << ',' << metrics.command_count << ',' << metrics.sum.comparisons << ',' << metrics.sum.visits
                << ',' << metrics.sum.allocations << ',' << metrics.sum.moves << ',' << std::setprecision(12)
                << double(metrics.sum.comparisons) / metrics.command_count << ',' << metrics.max_comparisons << ','
                << double(metrics.sum.visits) / metrics.command_count << ',' << metrics.max_visits << '\n';
        }
        csv.close();
    }
}

int main(int argc, char **argv)
{
    if (argc == 3 && std::string(argv[1]) == "validate")
    {
        try
        {
            load_workload(argv[2]);
            return 0;
        }
        catch (const std::exception &error)
        {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }

    if (argc != 6 && argc != 10)
    {
        std::cerr << "usage: bench validate INPUT\n";
        std::cerr << "usage: bench time|count INPUT W1|W2|W3 main|price-alt|topics-alt OUTPUT.csv [comparisons visits allocations moves]\n";
        return 2;
    }
    try
    {
        const std::string mode = argv[1], workload = argv[3], implementation = argv[4];
        if (workload != "W1" && workload != "W2" && workload != "W3")
            throw std::invalid_argument("unknown workload");
        if (mode == "count" && argc != 6)
            throw std::invalid_argument("counter totals are only accepted in time mode");
        if (implementation != "main" && implementation != "price-alt" && implementation != "topics-alt")
            throw std::invalid_argument("unknown implementation");
        if ((mode != "time" && mode != "count") || (mode == "count") != bool(KIT_COUNTERS_ENABLED))
            throw std::invalid_argument("use COUNTERS=ON for count and COUNTERS=OFF for time");
        const auto commands = load_workload(argv[2]);
        std::unique_ptr<AlertService> service;
        auto create_quiet_service = [&]
        {
            service = std::make_unique<AlertService>(
                true, implementation == "price-alt", implementation == "topics-alt", 10);
        };
        if (mode == "count")
        {
            create_quiet_service();
            write_command_metrics(*service, commands, argv[5]);
        }
        else
        {
            // kit::median_ns discards one warm-up and times only the replay.
            const double median_replay_ns = kit::median_ns(5, create_quiet_service, [&]
                                                           {
                for (const auto &command : commands) execute_command(*service, command); });
            // The suite supplies totals from its separate, identical counted replay.
            kit::Counters counts;
            if (argc == 10)
            {
                counts.comparisons = std::stoull(argv[6]);
                counts.visits = std::stoull(argv[7]);
                counts.allocations = std::stoull(argv[8]);
                counts.moves = std::stoull(argv[9]);
            }
            kit::CsvWriter(argv[5]).row({"team4", "alerts", workload, implementation, commands.size(), "replay", 5, median_replay_ns, counts});
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

#endif
