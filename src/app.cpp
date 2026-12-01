#include <map>
#include <vector>
#include <algorithm>
#include <limits>

#include "../include/team/parser.h"
#include "../include/team/app.h"

#include <iostream>

namespace alert_service
{

    AlertService::AlertService(bool init_quiet, bool init_use_alt,
                               bool init_use_alt_topics, long long init_inbox_size)
    {
        quiet = init_quiet;
        use_alt = init_use_alt;
        use_alt_topics = init_use_alt_topics;
        inbox_size = init_inbox_size;
        current_minute = 0;
        next_schedule_order = 0;
    }

    // Every alert goes through here so history and inbox stay in step.
    void AlertService::record_alert(const Alert &alert)
    {
        const std::string time = format_time(alert.minute);
        record_history(alert.user, time + " ALERT " + alert.topic + " " + alert.message);

        // main rejects K <= 0, but bench and tests can build an AlertService directly.
        if (inbox_size <= 0)
            return;

        linked_list<std::string> &inbox = inboxes[alert.user];
        const std::string line = "ALERT " + time + " " + alert.user + " " +
                                 alert.topic + " " + alert.message;

        if (inbox.empty())
            inbox.head_insert(line);
        else
            inbox.insert(inbox.get_tail(), line);

        // Oldest first, so the alert that falls out is always the head.
        if (static_cast<long long>(inbox.length()) > inbox_size)
            inbox.head_remove();
    }

    void AlertService::record_history(const std::string &user, const std::string &line)
    {
        linked_list<std::string> &events = histories[user];

        if (events.empty())
            events.head_insert(line);
        else
            events.insert(events.get_tail(), line);
    }

    topic_node<Subscription> *AlertService::find_or_create_topic(const std::string &topic)
    {
        if (use_alt_topics)
            return alt_topics.find_or_create(topic);
        return topics.find_or_create(topic);
    }

    topic_node<Subscription> *AlertService::find_topic(const std::string &topic)
    {
        if (use_alt_topics)
            return alt_topics.find(topic);
        return topics.find(topic);
    }

    void AlertService::topic_path(const std::string &topic,
                                  linked_list<topic_node<Subscription> *> &result)
    {
        if (use_alt_topics)
            alt_topics.path_nodes(topic, result);
        else
            topics.path_nodes(topic, result);
    }

    // The first delivery of a scheduled subscription strictly after now.
    // TICK has already fired every delivery at or before now, so this is the
    // delivery a publication made now waits for. Only called for "at" and
    // "every" subscriptions, so repeat_minutes is never 0.
    static long long next_delivery_after(const Subscription &sub, long long now)
    {
        if (sub.next_delivery_minute > now)
            return sub.next_delivery_minute;
        const long long passed = (now - sub.next_delivery_minute) / sub.repeat_minutes + 1;
        return sub.next_delivery_minute + passed * sub.repeat_minutes;
    }

    // Add a subscription and reject duplicate users on the same topic.

    void AlertService::subscribe(
        const std::string &user,
        const std::string &topic,
        const std::string &option,
        const std::string &typed,
        long long price_cents,
        long long at_minute,
        long long every_hours)
    {

        topic_node<Subscription> *topic_ptr = find_or_create_topic(topic);

        const auto indexed_topic = users_by_topic.find(topic_ptr);
        if (indexed_topic != users_by_topic.end() && indexed_topic->second.count(user) != 0)
        {
            if (!quiet)
                std::cout << "ERROR already subscribed " << user << ' ' << topic << '\n';
            return;
        }

        constexpr long long minutes_per_day = 24 * 60;

        long long first_due = -1;
        long long repeat_minutes = 0;

        if (option == "at")
        {
            // Find the first occurrence of this clock time strictly after now.
            repeat_minutes = minutes_per_day;
            first_due = current_minute - current_minute % minutes_per_day + at_minute;

            if (first_due <= current_minute)
                first_due += minutes_per_day;
        }
        else if (option == "every")
        {
            // The first interval starts when this subscription is created.
            // The parser rejects zero; check here for direct calls as well.
            if (every_hours <= 0)
            {
                if (!quiet)
                    std::cout << "ERROR bad command\n";
                return;
            }

            repeat_minutes = every_hours * 60;
            first_due = current_minute + repeat_minutes;
        }

        Subscription new_subscription;
        new_subscription.user = user;
        new_subscription.topic = topic;
        new_subscription.has_price_threshold = (option == "below");
        new_subscription.threshold_cents = price_cents;
        new_subscription.schedule_type = option;
        new_subscription.schedule_value = typed;
        new_subscription.next_delivery_minute = first_due;
        new_subscription.repeat_minutes = repeat_minutes;
        new_subscription.schedule_order = next_schedule_order++;

        if (new_subscription.has_price_threshold)
        {
            const PriceWatch watch{
                topic,
                new_subscription.threshold_cents,
                new_subscription.schedule_order,
                user};

            if (use_alt)
                alt_price_watches.insert(watch);
            else
                price_watches.insert(watch);
        }

        // The only copy of the subscription. Nothing in it changes after SUB.
        topic_ptr->subscribers().head_insert(new_subscription);
        users_by_topic[topic_ptr][user] = topic_ptr->subscribers().get_head();

        std::string line = format_time(current_minute) + " SUB " + topic;
        if (!typed.empty())
            line += " " + typed;
        record_history(user, line);

        if (!quiet)
            std::cout << "OK SUB " << user << ' ' << topic << '\n';
    }

    // Remove only the exact user/topic subscription.
    //
    // No list is walked: the index gives the subscription's node directly,
    // and deleting it takes O(1) (see below).
    void AlertService::unsubscribe(
        const std::string &user,
        const std::string &topic)
    {
        topic_node<Subscription> *topic_ptr = find_topic(topic);
        auto indexed_topic = topic_ptr == NULL ? users_by_topic.end()
                                               : users_by_topic.find(topic_ptr);
        if (indexed_topic == users_by_topic.end() ||
            indexed_topic->second.count(user) == 0)
        {
            if (!quiet)
                std::cout << "ERROR not subscribed " << user << ' ' << topic << '\n';
            return;
        }

        std::unordered_map<std::string, node<Subscription> *> &users = indexed_topic->second;
        node<Subscription> *target = users[user];
        // A copy, not a reference: set_data below may overwrite this node.
        const Subscription removed = target->data();

        if (removed.has_price_threshold)
        {
            // Rebuild the same key that SUB inserted.
            const PriceWatch watch{
                topic,
                removed.threshold_cents,
                removed.schedule_order,
                user};

            if (use_alt)
                alt_price_watches.remove(watch);
            else
                price_watches.remove(watch);
        }

        // Every held publication of this subscription waits for its next
        // delivery after now (earlier ones have already fired), so this one
        // key holds all of them.
        if (removed.repeat_minutes > 0)
            held.erase({next_delivery_after(removed, current_minute), removed.schedule_order});

        // Deleting from a singly linked list normally needs the node before
        // the target, and finding it means walking the list. PUB does not
        // depend on the order of a topic's subscribers (it sorts its matches
        // by schedule_order), so instead the head's subscription is copied
        // into the target node and the head node is deleted (Main & Savitch,
        // bag::erase_one). The moved subscription's index entry is updated.
        linked_list<Subscription> &subscribers = topic_ptr->subscribers();
        node<Subscription> *head = subscribers.get_head();
        if (target != head)
        {
            target->set_data(head->data());
            users[target->data().user] = target;
        }
        subscribers.head_remove();

        users.erase(user);
        if (users.empty())
            users_by_topic.erase(indexed_topic);

        record_history(user, format_time(current_minute) + " UNSUB " + topic);

        if (!quiet)
            std::cout << "OK UNSUB " << user << ' ' << topic << '\n';
    }

    // Publish a message to matching subscribers.
    // A user receives at most one notification for each publication.
    void AlertService::publish(
        const std::string &topic,
        const std::string &message)
    {
        // Select the most specific subscription that accepts publications (i.e the most concrete/longest topic path)
        std::map<std::string, Subscription> most_specific_by_user;
        linked_list<topic_node<Subscription> *> path;

        // The published topic and every topic above it: exactly the topics
        // whose subscribers this PUB reaches, so nobody else is looked at.
        topic_path(topic, path);

        for (node<topic_node<Subscription> *> *topic_cursor = path.get_head();
             topic_cursor != NULL; topic_cursor = topic_cursor->link())
        {
            linked_list<topic_node<Subscription> *>::count_visit();
            for (node<Subscription> *cursor = topic_cursor->data()->subscribers().get_head();
                 cursor != NULL; cursor = cursor->link())
            {
                linked_list<Subscription>::count_visit();
                const Subscription sub = cursor->data();

                if (sub.has_price_threshold)
                    continue;

                auto selected = most_specific_by_user.find(sub.user);
                if (selected == most_specific_by_user.end() ||
                    sub.topic.size() > selected->second.topic.size())
                {
                    most_specific_by_user.insert_or_assign(sub.user, sub);
                }
            }
        }

        // Sort the publish matches by their schedule order for alerts in right order
        std::vector<Subscription> matches;
        matches.reserve(most_specific_by_user.size());

        for (const auto &entry : most_specific_by_user)
            matches.push_back(entry.second);

        std::sort(matches.begin(), matches.end(),
                  [](const Subscription &a, const Subscription &b)
                  {
                      return a.schedule_order < b.schedule_order;
                  });

        // Postpone matched publication alert to PendingEvent for "at" and "every" options
        for (const Subscription &sub : matches)
        {
            if (sub.schedule_type == "at" || sub.schedule_type == "every")
            {
                const PendingEvent event{sub.user, sub.topic, topic, message};

                // The first PUB before a delivery creates its batch; later
                // ones add to the end of it.
                linked_list<PendingEvent> &batch =
                    held[{next_delivery_after(sub, current_minute), sub.schedule_order}];

                if (batch.empty())
                    batch.head_insert(event);
                else
                    batch.insert(batch.get_tail(), event);

                continue;
            }

            // Else just create and send alert right away
            Alert alert;
            alert.minute = current_minute;
            alert.user = sub.user;
            alert.topic = topic;
            alert.message = message;
            record_alert(alert);

            if (!quiet)
                std::cout << "ALERT " << format_time(alert.minute) << ' '
                          << alert.user << ' ' << alert.topic << ' '
                          << alert.message << '\n';
        }
    }

    // The list is oldest first, so the last n lines are the ones left after
    // skipping the first length - n. The walk still runs under --quiet so the
    // benchmarks measure what INBOX and HISTORY really cost.
    static void print_last(const linked_list<std::string> &lines, long long n, bool quiet)
    {
        long long skip = static_cast<long long>(lines.length()) - n;

        for (const node<std::string> *cursor = lines.get_head();
             cursor != NULL; cursor = cursor->link())
        {
            linked_list<std::string>::count_visit();
            if (skip > 0)
                --skip;
            else if (!quiet)
                std::cout << cursor->data() << '\n';
        }
    }

    void AlertService::print_inbox(const std::string &user, bool has_count, long long count) const
    {
        const auto found = inboxes.find(user);

        if (found != inboxes.end())
            print_last(found->second, has_count ? count : inbox_size, quiet);

        if (!quiet)
            std::cout << "END\n";
    }

    void AlertService::print_history(const std::string &user, bool has_count, long long count) const
    {
        const auto found = histories.find(user);

        if (found != histories.end())
        {
            const linked_list<std::string> &events = found->second;
            print_last(events, has_count ? count : static_cast<long long>(events.length()), quiet);
        }

        if (!quiet)
            std::cout << "END\n";
    }

    // Display basic linked-list statistics.
    void AlertService::print_stats() const
    {
        // Every line must start with "STATS " so diff checks can skip them.
        std::cout << "STATS ";
        if (use_alt_topics)
            stl_topic_tree<Subscription>::print_counters(std::cout);
        else
            topic_tree<Subscription>::print_counters(std::cout);

        // Each linked_list<Item> type keeps its own static counters, so add
        // up every list type the app uses (the same set bench.cpp totals).
        kit::Counters lists;
        lists += linked_list<Subscription>::get_counters();
        lists += linked_list<std::string>::get_counters();
        lists += linked_list<PendingEvent>::get_counters();
        lists += linked_list<PriceWatch>::get_counters();
        lists += linked_list<topic_node<Subscription> *>::get_counters();
        lists += linked_list<const binary_tree_node<PriceWatch> *>::get_counters();
        std::cout << "STATS ";
        lists.print(std::cout, "linked_list");

        std::cout << "STATS ";
        if (use_alt)
            stl_bst<PriceWatch>::print_counters(std::cout);
        else
            bst<PriceWatch>::print_counters(std::cout);
    }

    void AlertService::set_price(
        const std::string &item,
        long long price_cents)
    {
        const auto previous = last_price.find(item);
        const long long old_price =
            previous == last_price.end()
                ? std::numeric_limits<long long>::max()
                : previous->second;

        // Record every change. A rise can make a later drop cross a threshold again.
        last_price[item] = price_cents;

        if (price_cents >= old_price)
            return;

        // A threshold is crossed exactly when:
        //     new price < threshold <= old price
        //
        // The BST sorts thresholds highest first. Since real subscription orders
        // start at 0, order -1 sorts before every subscriber at that threshold.
        // range(low, high) includes low and excludes high.
        const PriceWatch low{item, old_price, -1, ""};
        const PriceWatch high{item, price_cents, -1, ""};

        linked_list<PriceWatch> crossed;

        if (use_alt)
            alt_price_watches.range(low, high, crossed);
        else
            price_watches.range(low, high, crossed);

        // The range is already in delivery order, including same-threshold ties.
        for (auto *current = crossed.get_head();
             current != nullptr;
             current = current->link())
        {
            linked_list<PriceWatch>::count_visit();
            const PriceWatch watch = current->data();
            const std::string message =
                "price " + format_cents(price_cents) +
                " below " + format_cents(watch.threshold_cents);

            record_alert(Alert{current_minute, watch.user, item, message});

            if (!quiet)
            {
                std::cout << "ALERT " << format_time(current_minute)
                          << ' ' << watch.user
                          << ' ' << item
                          << ' ' << message << '\n';
            }
        }
    }

    void AlertService::tick(long long minutes)
    {
        if (minutes < 0)
        {
            if (!quiet)
                std::cout << "TICK cannot be negative.\n";
            return;
        }

        const long long new_time = current_minute + minutes;

        // held is sorted by (due minute, schedule_order), which is exactly the
        // firing order, so stop at the first batch that is not due yet. Each
        // batch is already in publish order. A scheduled delivery with nothing
        // held has no batch and prints nothing, so it costs nothing here.
        while (!held.empty() && held.begin()->first.first <= new_time)
        {
            const long long due = held.begin()->first.first;
            const linked_list<PendingEvent> &batch = held.begin()->second;

            for (const node<PendingEvent> *cursor = batch.get_head();
                 cursor != NULL; cursor = cursor->link())
            {
                linked_list<PendingEvent>::count_visit();
                const PendingEvent event = cursor->data();
                const Alert alert{due, event.user, event.published_topic, event.message};

                record_alert(alert);
                if (!quiet)
                    std::cout << "ALERT " << format_time(alert.minute) << ' '
                              << alert.user << ' ' << alert.topic << ' '
                              << alert.message << '\n';
            }

            held.erase(held.begin());
        }

        current_minute = new_time;
        if (!quiet)
            std::cout << "TIME " << format_time(current_minute) << '\n';
    }

}
