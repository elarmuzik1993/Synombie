// SPDX-License-Identifier: GPL-3.0-or-later
// The lock-free hand-over between the message thread and the audio thread (AUDIO-THREAD.md R21, R27).
// From Model 51 X (tests/integration/HandOverTests.cpp); see NOTICE.
#include "support/AllocationTracker.h"
#include "synombie/engine/LockFreeHandOver.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <thread>

using synombie::engine::LockFreeHandOver;
using synombie::test::ScopedAllocationCounter;

namespace
{
std::atomic<int> alive { 0 };
std::atomic<int> constructed { 0 };

struct Counted
{
    explicit Counted (int v)
        : value (v)
    {
        ++alive;
        ++constructed;
    }
    ~Counted() { --alive; }
    Counted (const Counted&) = delete;
    Counted& operator= (const Counted&) = delete;

    int value;
};
} // namespace

TEST_CASE ("hand-over: the newest wins and the older ones come back", "[engine][handover]")
{
    alive = 0;
    {
        LockFreeHandOver<Counted, 8> handOver;

        for (int i = 1; i <= 3; ++i)
        {
            auto item = std::make_unique<Counted> (i);
            REQUIRE (handOver.publish (item));
            CHECK (item == nullptr);
        }

        auto* const newest = handOver.takeNewest();
        REQUIRE (newest != nullptr);
        CHECK (newest->value == 3);
        CHECK (handOver.takeNewest() == nullptr);
        CHECK (handOver.freeRetired() == 2);

        CHECK (handOver.retire (newest));
        CHECK (handOver.freeRetired() == 1);
        CHECK (alive == 0);
    }
}

TEST_CASE ("hand-over: a full ring refuses and leaves the item owned", "[engine][handover]")
{
    alive = 0;
    {
        LockFreeHandOver<Counted, 4> handOver;

        for (int i = 0; i < 4; ++i)
        {
            auto item = std::make_unique<Counted> (i);
            REQUIRE (handOver.publish (item));
        }

        auto extra = std::make_unique<Counted> (99);
        CHECK_FALSE (handOver.publish (extra));
        REQUIRE (extra != nullptr);
        CHECK (extra->value == 99);
    }
    CHECK (alive == 0);
}

TEST_CASE ("hand-over: destroying it frees what is inside both ways", "[engine][handover]")
{
    alive = 0;
    {
        LockFreeHandOver<Counted, 8> handOver;

        for (int i = 0; i < 3; ++i)
        {
            auto item = std::make_unique<Counted> (i);
            REQUIRE (handOver.publish (item));
        }
        handOver.retire (handOver.takeNewest()); // three now on the way back

        auto waiting = std::make_unique<Counted> (7);
        REQUIRE (handOver.publish (waiting)); // and one forward
        CHECK (alive == 4);
    }
    CHECK (alive == 0);
}

TEST_CASE ("hand-over: a full return ring parks the old ones", "[engine][handover]")
{
    alive = 0;
    {
        LockFreeHandOver<Counted, 4> handOver;

        const auto fill = [&]
        {
            for (int i = 0; i < 4; ++i)
            {
                auto item = std::make_unique<Counted> (i);
                REQUIRE (handOver.publish (item));
            }
        };

        fill();
        Counted* first = nullptr;
        Counted* second = nullptr;
        {
            ScopedAllocationCounter allocations;
            first = handOver.takeNewest(); // three go back
            CHECK (allocations.count() == 0);
        }
        CHECK (handOver.retire (first)); // the return ring is now full
        fill();
        {
            ScopedAllocationCounter allocations;
            second = handOver.takeNewest(); // three more: parked, the producer has freed nothing
            CHECK (handOver.retire (second));
            CHECK (allocations.count() == 0);
        }
        CHECK (alive == 8);

        CHECK (handOver.freeRetired() == 4);
        CHECK (handOver.takeNewest() == nullptr); // passes the parked ones on
        CHECK (handOver.freeRetired() == 4);
        CHECK (alive == 0);
    }
}

TEST_CASE ("hand-over: a producer that never frees is refused before anything is lost", "[engine][handover]")
{
    alive = 0;
    int published = 0;
    {
        LockFreeHandOver<Counted, 4> handOver;
        Counted* playing = nullptr;
        for (int i = 0; i < 100; ++i)
        {
            auto item = std::make_unique<Counted> (i);
            published += handOver.publish (item) ? 1 : 0;
            if (i % 3 == 0)
                if (auto* next = handOver.takeNewest())
                {
                    CHECK (handOver.retire (playing));
                    playing = next;
                }
        }
        CHECK (alive == published); // all still somewhere, none lost
        CHECK (handOver.retire (playing));

        // Freeing makes room again.
        while (handOver.freeRetired() > 0)
            (void) handOver.takeNewest();
        auto item = std::make_unique<Counted> (100);
        CHECK (handOver.publish (item));
    }
    CHECK (published == 8); // what the return ring and the parking hold
    CHECK (alive == 0);
}

TEST_CASE ("hand-over: two threads pass 100000 objects without the consumer allocating", "[engine][handover]")
{
    alive = 0;
    constructed = 0;
    constexpr int total = 100000;
    std::atomic<bool> producerDone { false };
    std::size_t consumerAllocations = 0;
    bool outOfOrder = false;

    {
        LockFreeHandOver<Counted, 8> handOver;

        std::thread producer (
            [&]
            {
                for (int i = 0; i < total;)
                {
                    auto item = std::make_unique<Counted> (i);
                    while (! handOver.publish (item))
                    {
                        handOver.freeRetired();
                        std::this_thread::yield();
                    }
                    ++i;
                    handOver.freeRetired();
                }
                producerDone = true;
            });

        std::thread consumer (
            [&]
            {
                ScopedAllocationCounter allocations;
                auto last = -1;
                Counted* playing = nullptr;

                while (! producerDone || last != total - 1)
                {
                    if (auto* next = handOver.takeNewest())
                    {
                        if (next->value <= last)
                            outOfOrder = true; // Catch2's macros stay on the test's thread
                        last = next->value;
                        handOver.retire (playing);
                        playing = next;
                    }
                    std::this_thread::yield();
                }

                handOver.retire (playing);
                consumerAllocations = allocations.count();
            });

        producer.join();
        consumer.join();
        handOver.freeRetired();
        handOver.takeNewest(); // anything parked goes on
        handOver.freeRetired();
    }

    CHECK (consumerAllocations == 0);
    CHECK_FALSE (outOfOrder);
    CHECK (constructed == total);
    CHECK (alive == 0);
}
