
#ifndef ALERT_SERVICE_H
#define ALERT_SERVICE_H

#include <string>
#include <cstddef>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "linked_list/linked_list.h"
#include "bst/bst.h"
#include "topic_tree/topic_tree.h"
#include "stl_bst.h"
#include "stl_topic_tree.h"

namespace alert_service
{

    struct Subscription
    {
        std::string user;
        std::string topic;

        bool has_price_threshold = false;
        long long threshold_cents = 0;

        // Schedule: "", "at", "below", or "every"
        std::string schedule_type;
        std::string schedule_value;

        // Simulated minute of the first delivery. Later deliveries follow
        // every repeat_minutes, so this never changes after SUB; see
        // next_delivery_after() in app.cpp.
        long long next_delivery_minute = -1;

        // Positive for a recurring delivery. Zero for an unscheduled subscription.
        long long repeat_minutes = 0;

        long long schedule_order = 0;

        bool operator==(const Subscription &other) const
        {
            return user == other.user && topic == other.topic;
        }
    };

    struct Alert
    {
        long long minute = 0;
        std::string user;
        std::string topic;
        std::string message;

        bool operator==(const Alert &other) const
        {
            return user == other.user &&
                   topic == other.topic &&
                   message == other.message;
        }
    };

    struct PendingEvent
    {
        std::string user;
        std::string subscription_topic;
        std::string published_topic;
        std::string message;

        bool operator==(const PendingEvent &other) const
        {
            return user == other.user &&
                   subscription_topic == other.subscription_topic &&
                   published_topic == other.published_topic &&
                   message == other.message;
        }
    };

    // One active SUB <user> <item> below <threshold>.
    // The tree orders entries exactly as PRICE must deliver them.
    struct PriceWatch
    {
        std::string item;
        long long threshold_cents = 0;
        long long order = 0; // Existing Subscription::schedule_order.
        std::string user;

        bool operator<(const PriceWatch &other) const
        {
            // Keep all subscriptions for the same item together.
            if (item != other.item)
                return item < other.item;

            // Higher thresholds deliver first.
            if (threshold_cents != other.threshold_cents)
                return threshold_cents > other.threshold_cents;

            // At the same threshold, the earlier SUB delivers first.
            return order < other.order;
        }

        // BST uses both < and >.
        bool operator>(const PriceWatch &other) const
        {
            return other < *this;
        }
    };

    class AlertService
    {
    public:
        AlertService(bool init_quiet = false, bool init_use_alt = false,
                     bool init_use_alt_topics = false, long long init_inbox_size = 10);

        void subscribe(const std::string &user, const std::string &topic,
                       const std::string &option = "", const std::string &typed = "",
                       long long price_cents = 0, long long at_minute = 0,
                       long long every_hours = 0);

        void unsubscribe(const std::string &user,
                         const std::string &topic);

        void publish(const std::string &topic,
                     const std::string &message);

        void set_price(const std::string &item, long long price_cents);

        void tick(long long minutes);

        void print_inbox(const std::string &user, bool has_count = false, long long count = 0) const;
        void print_history(const std::string &user, bool has_count = false, long long count = 0) const;
        void print_stats() const;

    private:
        bool quiet;
        bool use_alt;
        bool use_alt_topics;
        long long inbox_size;
        topic_tree<Subscription> topics;
        stl_topic_tree<Subscription> alt_topics;
        // For each topic, user -> that user's node in the topic's subscriber
        // list. SUB checks for a duplicate and UNSUB finds the node to delete
        // with hash lookups instead of walking the list. Both topic
        // implementations keep topic node addresses stable.
        std::unordered_map<const topic_node<Subscription> *,
                           std::unordered_map<std::string, node<Subscription> *>> users_by_topic;
        // One list per user, oldest first, so INBOX and HISTORY only walk that
        // user's own lines (RUBRIC requires this for HISTORY). The lines are
        // stored already formatted because they never change once written.
        std::map<std::string, linked_list<std::string>> inboxes;
        std::map<std::string, linked_list<std::string>> histories;
        void record_alert(const Alert &alert);
        void record_history(const std::string &user, const std::string &line);
        // (due minute, schedule_order) -> publications held for that one
        // delivery, in publish order. The map is sorted in exactly the order
        // TICK must fire deliveries, so TICK only touches batches that are
        // due, and UNSUB cancels a subscription's held publications by
        // erasing one key.
        std::map<std::pair<long long, long long>, linked_list<PendingEvent>> held;
        bst<PriceWatch> price_watches;
        stl_bst<PriceWatch> alt_price_watches;
        // Stored items with assigned prices
        std::map<std::string, long long> last_price;

        long long current_minute;
        long long next_schedule_order;

        // The only functions that check use_alt_topics. Everything else goes
        // through them, so --topics=alt swaps the tree without touching
        // the delivery logic.
        topic_node<Subscription> *find_or_create_topic(const std::string &topic);
        topic_node<Subscription> *find_topic(const std::string &topic);
        void topic_path(const std::string &topic,
                        linked_list<topic_node<Subscription> *> &result);
    };

}

#endif
