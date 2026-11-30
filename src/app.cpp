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

    void AlertService::record_alert(const Alert& alert)
    {
        // Always keep the full record in history.
        history_alerts.head_insert(alert);

        // Capacity zero means the inbox stores no alerts.
        if (inbox_size <= 0)
            return;

        // Add the newest alert at the front of the inbox.
        inbox_alerts.head_insert(alert);

        // Count this user's alerts in the inbox.
        std::size_t user_count = 0;

        node<Alert>* current = inbox_alerts.get_head();

        while (current != NULL)
        {
            linked_list<Alert>::count_visit();
            if (current->data().user == alert.user)
                ++user_count;

            current = current->link();
        }

        // If this user exceeds K, remove their oldest alert.
        while (user_count > static_cast<std::size_t>(inbox_size))
        {
            node<Alert>* previous = NULL;
            node<Alert>* current_node = inbox_alerts.get_head();

            node<Alert>* oldest = NULL;
            node<Alert>* oldest_previous = NULL;

            // The list is newest first, so the last matching
            // node is this user's oldest inbox alert.
            while (current_node != NULL)
            {
                linked_list<Alert>::count_visit();
                if (current_node->data().user == alert.user)
                {
                    oldest = current_node;
                    oldest_previous = previous;
                }

                previous = current_node;
                current_node = current_node->link();
            }

            if (oldest == NULL)
                break;

            if (oldest_previous == NULL)
                inbox_alerts.head_remove();
            else
                inbox_alerts.remove(oldest_previous);

            --user_count;
        }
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

    // Add a subscription.
    // If the user already subscribed to the exact topic,
    // replace the existing subscription instead of adding a duplicate.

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

        // Only this topic's own subscribers are checked, not everyone's.
        for (node<Subscription> *cursor = topic_ptr->subscribers().get_head();
             cursor != NULL; cursor = cursor->link())
        {
            linked_list<Subscription>::count_visit();
            if (cursor->data().user == user)
            {
                if (!quiet)
                    std::cout << "ERROR already subscribed " << user << ' ' << topic << std::endl;
                return;
            }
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
                user
            };

            if (use_alt)
                alt_price_watches.insert(watch);
            else
                price_watches.insert(watch);
        }

        subscriptions.head_insert(new_subscription);
        // PUB reads this copy. It only uses fields that never change after
        // SUB (user, topic, price flag, schedule_type, schedule_order), so it
        // cannot drift from the copy tick() updates in subscriptions.
        topic_ptr->subscribers().head_insert(new_subscription);

        if (!quiet)
            std::cout << "OK SUB " << user << ' ' << topic << '\n';
    }

    // Remove only the exact user/topic subscription.
    void AlertService::unsubscribe(
        const std::string &user,
        const std::string &topic)
    {
        // Find the exact subscription and keep its predecessor for removal.
        node<Subscription> *previous = nullptr;
        auto *current = subscriptions.get_head();

        while (current != nullptr)
        {
            linked_list<Subscription>::count_visit();
            const Subscription sub = current->data();
            if (sub.user == user && sub.topic == topic)
                break;

            previous = current;
            current = current->link();
        }

        if (current == nullptr)
        {
            if (!quiet)
                std::cout << "ERROR not subscribed " << user << ' ' << topic << '\n';
            return;
        }

        const Subscription removed = current->data();
        if (removed.has_price_threshold)
        {
            // Rebuild the same key that SUB inserted.
            const PriceWatch watch{
                topic,
                removed.threshold_cents,
                removed.schedule_order,
                user
            };

            if (use_alt)
                alt_price_watches.remove(watch);
            else
                price_watches.remove(watch);
        }

        if (previous == nullptr)
            subscriptions.head_remove();
        else
            subscriptions.remove(previous);

        // Remove the copy that subscribe() put in the topic tree.
        topic_node<Subscription> *topic_ptr = find_topic(topic);
        node<Subscription> *before = NULL;
        node<Subscription> *cursor = topic_ptr->subscribers().get_head();

        while (cursor != NULL)
        {
            linked_list<Subscription>::count_visit();
            if (cursor->data().user == user)
                break;
            before = cursor;
            cursor = cursor->link();
        }

        if (cursor != NULL)
        {
            if (before == NULL)
                topic_ptr->subscribers().head_remove();
            else
                topic_ptr->subscribers().remove(before);
        }

        // Cancel publications held by this subscription. The published topic
        // may be a child path, so match against subscription_topic.
        node<PendingEvent> *previous_event = nullptr;
        auto *event_node = pending_events.get_head();

        while (event_node != nullptr)
        {
            linked_list<PendingEvent>::count_visit();
            const PendingEvent event = event_node->data();

            // Save the next node before removal, which deletes event_node.
            auto *next = event_node->link();

            if (event.user == user && event.subscription_topic == topic)
            {
                if (previous_event == nullptr)
                    pending_events.head_remove();
                else
                    pending_events.remove(previous_event);

                // Keep the predecessor in place for consecutive removals.
            }
            else
            {
                previous_event = event_node;
            }

            event_node = next;
        }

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

                auto *tail = pending_events.get_tail();
                if (tail != nullptr)
                    pending_events.insert(tail, event);
                else
                    pending_events.head_insert(event);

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

    // Display the user's inbox.
    // Alerts are stored newest first.
    void AlertService::print_inbox(const std::string &user, bool /* has_count */, long long /* count */) const
    {
        if (!quiet)
            std::cout << "\nInbox for " << user << ":\n";

        const node<Alert> *current = inbox_alerts.get_head();
        bool found = false;

        while (current != NULL)
        {
            linked_list<Alert>::count_visit();
            Alert alert = current->data();

            if (alert.user == user)
            {
                if (!quiet)
                    std::cout << "[" << alert.topic << "] "
                          << alert.message << '\n';
                found = true;
            }

            current = current->link();
        }

        if (!found && !quiet)
            std::cout << "No alerts.\n";
    }

    // Display the user's full notification history.
    void AlertService::print_history(const std::string &user, bool /* has_count */, long long /* count */) const
    {
        if (!quiet)
            std::cout << "\nHistory for " << user << ":\n";

        const node<Alert> *current = history_alerts.get_head();
        bool found = false;

        while (current != NULL)
        {
            linked_list<Alert>::count_visit();
            Alert alert = current->data();

            if (alert.user == user)
            {
                if (!quiet)
                    std::cout << "[" << alert.topic << "] "
                          << alert.message << '\n';
                found = true;
            }

            current = current->link();
        }

        if (!found && !quiet)
            std::cout << "No history.\n";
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

        std::cout << "STATS ";
        linked_list<Subscription>::print_counters(std::cout);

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

        using SubscriptionKey = std::pair<std::string, std::string>;

        struct DeliveryTime
        {
            long long minute;
            long long order;
        };

        std::map<SubscriptionKey, DeliveryTime> due;

        for (auto *current = subscriptions.get_head();
             current != nullptr;
             current = current->link())
        {
            linked_list<Subscription>::count_visit();
            Subscription sub = current->data();

            if (sub.repeat_minutes == 0 || sub.next_delivery_minute > new_time)
                continue;

            // Save the first due time so the queued alerts get the correct timestamp.
            due.emplace(SubscriptionKey{sub.user, sub.topic},
                        DeliveryTime{sub.next_delivery_minute, sub.schedule_order});

            // All queued publications go out at the first due time. No PUB commands
            // can arrive during this TICK, so skip the remaining empty intervals.
            const long long intervals =
                (new_time - sub.next_delivery_minute) / sub.repeat_minutes + 1;

            sub.next_delivery_minute += intervals * sub.repeat_minutes;
            current->set_data(sub);
        }

        struct Delivery
        {
            DeliveryTime time;
            PendingEvent event;
        };
        std::vector<Delivery> deliveries;

        if (!due.empty())
        {
            node<PendingEvent> *previous = nullptr;
            auto *current = pending_events.get_head();

            while (current)
            {
                linked_list<PendingEvent>::count_visit();
                const PendingEvent event = current->data();
                auto *next = current->link();
                const auto match = due.find({event.user, event.subscription_topic});

                if (match != due.end())
                {
                    deliveries.push_back({match->second, event});
                    if (previous)
                        pending_events.remove(previous);
                    else
                        pending_events.head_remove();
                }
                else
                {
                    previous = current;
                }

                current = next;
            }
        }

        // Equal keys are publications for the same subscription. Stable sorting keeps those publications in their original order
        std::stable_sort(deliveries.begin(), deliveries.end(),
                         [](const Delivery &a, const Delivery &b)
                         {
                             if (a.time.minute != b.time.minute)
                                 return a.time.minute < b.time.minute;
                             return a.time.order < b.time.order;
                         });

        for (const Delivery &delivery : deliveries)
        {
            const Alert alert{delivery.time.minute,
                              delivery.event.user,
                              delivery.event.published_topic,
                              delivery.event.message};

            record_alert(alert);
            if (!quiet)
                std::cout << "ALERT " << format_time(alert.minute) << ' '
                      << alert.user << ' ' << alert.topic << ' '
                      << alert.message << '\n';
        }

        current_minute = new_time;
        if (!quiet)
            std::cout << "TIME " << format_time(current_minute) << '\n';
    }

}
