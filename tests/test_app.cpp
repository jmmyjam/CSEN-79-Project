//Quality Lead - Alert Service Unit Tests

#include "doctest/doctest.h"

#include "../include/team/app.h"

#include <iostream>

#include <sstream>

#include <string>

using namespace alert_service;

// Helper class to capture output from std::cout.

class OutputCapture

{

private:

    std::ostringstream output;

    std::streambuf* original;

public:

    OutputCapture()

        : original(std::cout.rdbuf(output.rdbuf()))

    {

    }

    ~OutputCapture()

    {

        std::cout.rdbuf(original);

    }

    std::string str() const

    {

        return output.str();

    }

    void clear()

    {

        output.str("");

        output.clear();

    }

};

// Helper function to check whether output contains text.

static bool contains_text(const std::string& output,

                          const std::string& text)

{

    return output.find(text) != std::string::npos;

}

// Helper function to count occurrences of a message.

static size_t count_occurrences(const std::string& output,

                                const std::string& text)

{

    size_t count = 0;

    size_t position = 0;

    while ((position = output.find(text, position))

           != std::string::npos)

    {

        ++count;

        position += text.length();

    }

    return count;

}

// --------------------------------------------------

// SUBSCRIPTION TESTS

// --------------------------------------------------

TEST_CASE("AlertService starts empty")

{
    OutputCapture capture;
    AlertService service;

    service.print_inbox("alice");
    CHECK(contains_text(capture.str(), "No alerts."));
}

TEST_CASE("AlertService adds a subscription")

{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");
    capture.clear();
    service.publish("news", "Test update");
    CHECK(contains_text(capture.str(), "Test update"));
}

TEST_CASE("AlertService rejects duplicate subscriptions")
{
    OutputCapture capture;
    AlertService service;

    // Create the original subscription.
    service.subscribe("alice", "news");

    capture.clear();

    // Attempt to subscribe to the same topic again.
    service.subscribe("alice", "news");

    // Duplicate subscriptions must be rejected.
    CHECK(contains_text(capture.str(),
        "ERROR already subscribed alice news"));

    capture.clear();

    // The original subscription should still work.
    service.publish("news", "Test update");

    // Alice should receive exactly one alert.
    CHECK(count_occurrences(capture.str(), "Test update") == 1);
}


TEST_CASE("AlertService supports multiple subscribers")

{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");
    service.subscribe("bob", "news");
    capture.clear();
    service.publish("news", "Test update");
    CHECK(count_occurrences(capture.str(), "Test update") == 2);
}

// --------------------------------------------------

// PUBLISH AND DELIVERY TESTS

// --------------------------------------------------

TEST_CASE("AlertService delivers an immediate alert")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.publish("news", "Breaking news");

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "Breaking news"));

}

TEST_CASE("AlertService matches hierarchical topics")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.publish("news/sports/soccer", "Soccer update");

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "Soccer update"));

}

TEST_CASE("AlertService does not match unrelated topics")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.publish("weather", "Rain tomorrow");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Rain tomorrow"));

}

TEST_CASE("AlertService does not match partial topic names")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.publish("newsletter", "Weekly update");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Weekly update"));

}

TEST_CASE("Child subscription does not receive parent events")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news/sports");

    service.publish("news", "General news");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "General news"));

}

TEST_CASE("AlertService prevents duplicate alerts")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.subscribe("alice", "news/sports");

    service.subscribe("alice", "news/sports/soccer");

    service.publish("news/sports/soccer", "Goal scored");

    capture.clear();

    service.print_inbox("alice");

    CHECK(count_occurrences(capture.str(), "Goal scored") == 1);

}

TEST_CASE("AlertService delivers events to multiple users")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.subscribe("bob", "news");

    service.publish("news", "Important update");

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "Important update"));

    capture.clear();

    service.print_inbox("bob");

    CHECK(contains_text(capture.str(), "Important update"));

}

TEST_CASE("Publishing without subscribers produces no alerts")

{
    OutputCapture capture;
    AlertService service;

    service.publish("news", "Breaking news");
    CHECK(capture.str().empty());
}

// --------------------------------------------------

// UNSUBSCRIBE TESTS

// --------------------------------------------------

TEST_CASE("AlertService removes a subscription")

{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");
    capture.clear();
    service.unsubscribe("alice", "news");
    CHECK(contains_text(capture.str(), "OK UNSUB alice news"));
    capture.clear();
    service.publish("news", "Test update");
    CHECK(capture.str().empty());
}

TEST_CASE("Unsubscribed user receives no new alerts")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.unsubscribe("alice", "news");

    service.publish("news", "New message");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "New message"));

}

TEST_CASE("Unsubscribe removes only the exact topic")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.subscribe("alice", "news/sports");

    service.unsubscribe("alice", "news");

    service.publish("news", "General update");

    service.publish("news/sports", "Sports update");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "General update"));

    CHECK(contains_text(capture.str(), "Sports update"));

}

TEST_CASE("Unsubscribing one user does not affect another")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.subscribe("bob", "news");

    service.unsubscribe("alice", "news");

    service.publish("news", "News update");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "News update"));

    capture.clear();

    service.print_inbox("bob");

    CHECK(contains_text(capture.str(), "News update"));

}

TEST_CASE("Unsubscribe handles nonexistent subscriptions")

{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");
    capture.clear();
    service.unsubscribe("bob", "weather");
    CHECK(contains_text(capture.str(), "ERROR"));
    capture.clear();
    service.publish("news", "Test update");
    CHECK(contains_text(capture.str(), "Test update"));
}

// --------------------------------------------------

// PRICE ALERT TESTS

// --------------------------------------------------

TEST_CASE("Price below threshold triggers an alert")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "phone", "below", "600", 60000);

    service.set_price("phone", 55000);

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "price "));

}

TEST_CASE("Price equal to threshold does not trigger an alert")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "phone", "below", "600", 60000);

    capture.clear();

    service.set_price("phone", 60000);

    CHECK(capture.str().empty());

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "price "));

}

TEST_CASE("Price above threshold does not trigger an alert")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "phone", "below", "600", 60000);

    service.set_price("phone", 65000);

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "price "));

}

TEST_CASE("Price alert fires again after price recrosses threshold")
{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "phone", "below", "600", 60000);

    // First drop below the threshold triggers an alert.
    service.set_price("phone", 55000);

    // Remaining below the threshold should not trigger another alert.
    service.set_price("phone", 52000);

    // Price rises above the threshold.
    service.set_price("phone", 65000);

    // Second drop below the threshold triggers another alert.
    service.set_price("phone", 50000);

    capture.clear();

    service.print_inbox("alice");

    // Exactly two threshold crossings occurred.
    CHECK(count_occurrences(capture.str(), "price ") == 2);
}




TEST_CASE("Price alerts notify only eligible users")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "phone", "below", "600", 60000);

    service.subscribe("bob", "phone", "below", "500", 50000);

    service.set_price("phone", 55000);

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "price "));

    capture.clear();

    service.print_inbox("bob");

    CHECK_FALSE(contains_text(capture.str(), "price "));

    service.set_price("phone", 45000);

    capture.clear();

    service.print_inbox("bob");

    CHECK(contains_text(capture.str(), "price "));

}

TEST_CASE("Price updates do not affect unrelated items")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "phone", "below", "600", 60000);

    service.set_price("laptop", 40000);

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "price "));

}

TEST_CASE("Duplicate subscription preserves original price threshold")
{
    OutputCapture capture;
    AlertService service;

    // Subscribe with an original threshold of $600.
    service.subscribe("alice", "phone", "below", "600", 60000);

    capture.clear();

    // Attempt to change the threshold to $500.
    service.subscribe("alice", "phone", "below", "500", 50000);

    // The duplicate subscription must be rejected.
    CHECK(contains_text(capture.str(),
        "ERROR already subscribed alice phone"));

    capture.clear();

    // A price of $550 is below the original $600 threshold.
    service.set_price("phone", 55000);

    // Verify that the original threshold remains active.
    CHECK(contains_text(capture.str(),
        "price 550.00 below 600.00"));
}


// --------------------------------------------------

// SIMULATED CLOCK TESTS

// --------------------------------------------------

TEST_CASE("Simulated clock starts at day 0")

{

    OutputCapture capture;

    AlertService service;

    service.tick(0);

    CHECK(contains_text(capture.str(), "D0 00:00"));

}

TEST_CASE("Simulated clock advances correctly")

{

    OutputCapture capture;

    AlertService service;

    service.tick(480);

    CHECK(contains_text(capture.str(), "D0 08:00"));

}

TEST_CASE("Simulated clock rolls over to next day")

{

    OutputCapture capture;

    AlertService service;

    service.tick(1440);

    CHECK(contains_text(capture.str(), "D1 00:00"));

}

TEST_CASE("Simulated clock supports multiple ticks")

{

    OutputCapture capture;

    AlertService service;

    service.tick(60);

    service.tick(30);

    CHECK(contains_text(capture.str(), "D0 01:30"));

}

TEST_CASE("Simulated clock rejects negative ticks")

{

    OutputCapture capture;

    AlertService service;

    service.tick(60);

    service.tick(-30);

    capture.clear();

    service.tick(0);

    CHECK(contains_text(capture.str(), "D0 01:00"));

}

// --------------------------------------------------

// INBOX TESTS

// --------------------------------------------------


TEST_CASE("Empty inbox prints END")
{
    OutputCapture capture;
    AlertService service;

    service.print_inbox("alice");

    // An empty inbox should only print END.
    CHECK(capture.str() == "END\n");
}


TEST_CASE("Inbox displays alerts oldest first")
{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");

    service.publish("news", "First message");
    service.publish("news", "Second message");

    capture.clear();

    service.print_inbox("alice");

    // Verify exact output and chronological order.
    CHECK(capture.str() ==
          "ALERT D0 00:00 alice news First message\n"
          "ALERT D0 00:00 alice news Second message\n"
          "END\n");
}



// --------------------------------------------------

// REQUIREMENT-BASED TESTS

// These may fail until application development

// is completed.

// --------------------------------------------------

TEST_CASE("Daily scheduled alert waits until delivery time")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "horoscope/leo",

                      "at", "08:00", 0, 480);

    service.publish("horoscope/leo", "Daily horoscope");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Daily horoscope"));

    service.tick(479);

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Daily horoscope"));

    service.tick(1);

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "Daily horoscope"));

}

TEST_CASE("Recurring alert waits for its scheduled interval")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news",

                      "every", "6", 0, 0, 6);

    service.publish("news", "Scheduled news");

    service.tick(359);

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Scheduled news"));

    service.tick(1);

    capture.clear();

    service.print_inbox("alice");

    CHECK(contains_text(capture.str(), "Scheduled news"));

}

TEST_CASE("Unsubscribe cancels pending scheduled alerts")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news",

                      "every", "6", 0, 0, 6);

    service.publish("news", "Pending update");

    service.unsubscribe("alice", "news");

    service.tick(360);

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Pending update"));

}

TEST_CASE("Most specific subscription determines delivery time")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.subscribe("alice", "news/sports",

                      "every", "6", 0, 0, 6);

    service.publish("news/sports", "Sports update");

    capture.clear();

    service.print_inbox("alice");

    CHECK_FALSE(contains_text(capture.str(), "Sports update"));

    service.tick(360);

    capture.clear();

    service.print_inbox("alice");

    CHECK(count_occurrences(capture.str(), "Sports update") == 1);

}

TEST_CASE("History displays alerts oldest first")

{

    OutputCapture capture;

    AlertService service;

    service.subscribe("alice", "news");

    service.publish("news", "First event");

    service.publish("news", "Second event");

    capture.clear();

    service.print_history("alice");

    std::string output = capture.str();

    REQUIRE(contains_text(output, "First event"));

    REQUIRE(contains_text(output, "Second event"));

    CHECK(output.find("First event") <

          output.find("Second event"));

}

// --------------------------------------------------
// ADDITIONAL REQUIREMENT-BASED TESTS
// --------------------------------------------------

TEST_CASE("Inbox respects configured capacity")
{
    OutputCapture capture;

    // Configure inbox capacity to two alerts.
    AlertService service(false, false, false, 2);

    service.subscribe("alice", "news");

    service.publish("news", "First");
    service.publish("news", "Second");
    service.publish("news", "Third");

    capture.clear();

    service.print_inbox("alice");

    // Only the two most recent alerts should remain.
    CHECK(capture.str() ==
          "ALERT D0 00:00 alice news Second\n"
          "ALERT D0 00:00 alice news Third\n"
          "END\n");
}

TEST_CASE("Inbox respects optional count")
{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");

    service.publish("news", "First");
    service.publish("news", "Second");
    service.publish("news", "Third");

    capture.clear();

    service.print_inbox("alice", true, 1);

    // Only the most recent alert should be printed.
    CHECK(capture.str() ==
          "ALERT D0 00:00 alice news Third\n"
          "END\n");
}

TEST_CASE("Empty history prints END")
{
    OutputCapture capture;
    AlertService service;

    service.print_history("alice");

    CHECK(capture.str() == "END\n");
}

TEST_CASE("History records subscriptions alerts and unsubscriptions")
{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");
    service.publish("news", "Breaking news");
    service.unsubscribe("alice", "news");

    capture.clear();

    service.print_history("alice");

    CHECK(capture.str() ==
          "D0 00:00 SUB news\n"
          "D0 00:00 ALERT news Breaking news\n"
          "D0 00:00 UNSUB news\n"
          "END\n");
}

TEST_CASE("History respects optional count")
{
    OutputCapture capture;
    AlertService service;

    service.subscribe("alice", "news");
    service.publish("news", "First");
    service.publish("news", "Second");

    capture.clear();

    service.print_history("alice", true, 2);

    CHECK(capture.str() ==
          "D0 00:00 ALERT news First\n"
          "D0 00:00 ALERT news Second\n"
          "END\n");
}

TEST_CASE("History retains alerts after inbox eviction")
{
    OutputCapture capture;
    AlertService service(false, false, false, 1);

    service.subscribe("alice", "news");

    service.publish("news", "First");
    service.publish("news", "Second");

    capture.clear();

    service.print_history("alice");

    // History must retain events removed from the inbox.
    CHECK(capture.str() ==
          "D0 00:00 SUB news\n"
          "D0 00:00 ALERT news First\n"
          "D0 00:00 ALERT news Second\n"
          "END\n");
}

TEST_CASE("Quiet mode suppresses normal application output")
{
    OutputCapture capture;

    // Enable quiet mode.
    AlertService service(true);

    service.subscribe("alice", "news");
    service.publish("news", "Breaking news");
    service.tick(60);
    service.print_inbox("alice");
    service.print_history("alice");
    service.unsubscribe("alice", "news");

    CHECK(capture.str().empty());
}

TEST_CASE("Quiet mode still prints statistics")
{
    OutputCapture capture;
    AlertService service(true);

    service.subscribe("alice", "news");

    capture.clear();

    service.print_stats();

    CHECK(contains_text(capture.str(), "STATS "));
}
