/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "axmol/base/Scheduler.h"

using namespace ax;

namespace
{
struct TestScheduler : Scheduler
{
    using Scheduler::schedulePerFrame;
};
}  // namespace

TEST_SUITE("base/Scheduler")
{
    TEST_CASE("destructor_reschedule")
    {
        auto* scheduler = new TestScheduler();
        int target = 0, calls = 0;
        auto lifetime = std::shared_ptr<int>(
            nullptr, [&](int*) { scheduler->schedulePerFrame([&](float) { ++calls; }, &target, 0, false); });
        scheduler->schedulePerFrame([lifetime](float) {}, &target, 0, false);
        lifetime.reset();

        scheduler->unscheduleUpdate(&target);
        scheduler->update(0.25f);
        CHECK_EQ(calls, 1);

        scheduler->unscheduleUpdate(&target);
        scheduler->update(0.25f);
        CHECK_EQ(calls, 1);
        scheduler->release();
    }

    TEST_CASE("deferred_destructor_unschedule")
    {
        int first = 0, second = 0;
        int firstDestroyed = 0, secondDestroyed = 0;
        TestScheduler scheduler;
        auto firstLifetime  = std::shared_ptr<int>(nullptr, [&](int*) {
            ++firstDestroyed;
            scheduler.unscheduleUpdate(&second);
        });
        auto secondLifetime = std::shared_ptr<int>(nullptr, [&](int*) { ++secondDestroyed; });
        scheduler.schedulePerFrame([&, firstLifetime](float) {
            scheduler.unscheduleUpdate(&first);
            CHECK_EQ(firstDestroyed, 0);
        }, &first, 0, false);
        scheduler.schedulePerFrame([secondLifetime](float) {}, &second, 0, false);
        firstLifetime.reset();
        secondLifetime.reset();

        scheduler.update(0.25f);
        CHECK_EQ(firstDestroyed, 1);
        CHECK_EQ(secondDestroyed, 1);
        scheduler.update(0.25f);
        CHECK_EQ(firstDestroyed, 1);
        CHECK_EQ(secondDestroyed, 1);
    }

    TEST_CASE("batch_timer_sync")
    {
        auto* scheduler = new Scheduler();
        std::array<int, 3> targets{0, 1, 2};
        std::array<int, 3> firedFrame{-1, -1, -1};
        int bgTicks      = 0;
        int currentFrame = 0;

        // Keep targets[0] permanently present in the timer table.
        scheduler->schedule([&](float) { ++bgTicks; }, &targets[0], 0.0f, AX_REPEAT_FOREVER, 0.0f, false, "bg");

        // Trigger batch scheduling from a timer callback on targets[2].
        scheduler->schedule([&](float) {
            for (int i = 0; i < 3; ++i)
            {
                scheduler->schedule([&, i](float) { firedFrame[i] = currentFrame; }, &targets[i], 0.0f, 0, 0.05f, false,
                                    "batch");
            }
        }, &targets[2], 0.0f, 0, 0.0f, false, "trigger");

        constexpr float kDt = 1.0f / 60.0f;
        for (currentFrame = 1; currentFrame <= 20; ++currentFrame)
        {
            scheduler->update(kDt);
        }

        CHECK(firedFrame[0] > 0);
        CHECK_EQ(firedFrame[0], firedFrame[1]);
        CHECK_EQ(firedFrame[1], firedFrame[2]);
        // Frame 1 consumes _elapsed == -1; frames 2..20 trigger bgTicks (19 times, never double-ticked).
        CHECK_EQ(bgTicks, 19);

        scheduler->unscheduleAll();
        scheduler->release();
    }

    TEST_CASE("same_key_replacement")
    {
        auto* scheduler = new Scheduler();
        int target = 0, oldCalls = 0, newCalls = 0;
        constexpr float dt = 0.25f;
        float delay        = 0.0f;
        SUBCASE("interval callback")
        {
            delay = 0.0f;
        }
        SUBCASE("delay callback")
        {
            delay = dt;
        }

        scheduler->schedule([&](float) {
            ++oldCalls;
            scheduler->unschedule("key", &target);
            scheduler->schedule([&](float) { ++newCalls; }, &target, dt, 0, 0.0f, false, "key");
        }, &target, dt, 0, delay, false, "key");

        scheduler->update(dt);  // initialize original
        scheduler->update(dt);  // replace original, initialize replacement in the extra wave
        CHECK(scheduler->isScheduled("key", &target));
        CHECK_EQ(newCalls, 0);
        scheduler->update(dt);
        CHECK_EQ(oldCalls, 1);
        CHECK_EQ(newCalls, 1);
        CHECK_FALSE(scheduler->isScheduled("key", &target));
        scheduler->release();
    }

    TEST_CASE("timer_reset_sync")
    {
        struct Target : Object
        {
            std::function<void()> onTick;
            void tick(float) { onTick(); }
        };

        constexpr float dt = 0.25f;
        float delay        = 0.0f;
        SUBCASE("interval callback")
        {
            delay = 0.0f;
        }
        SUBCASE("delay callback")
        {
            delay = dt;
        }

        for (bool useSelector : {false, true})
        {
            CAPTURE(useSelector);
            Target self, peer;
            Scheduler scheduler;
            const auto selector = AX_SCHEDULE_SELECTOR(Target::tick);
            auto schedule       = [&](Target* target, float interval, unsigned int repeat, float firstDelay) {
                if (useSelector)
                    scheduler.schedule(selector, target, interval, repeat, firstDelay, false);
                else
                    scheduler.schedule([target](float elapsed) { target->tick(elapsed); }, target, interval, repeat,
                                       firstDelay, false, "key");
            };

            int frame = 0;
            std::vector<int> selfFrames, peerFrames;
            peer.onTick = [&] { peerFrames.push_back(frame); };
            self.onTick = [&] {
                selfFrames.push_back(frame);
                if (selfFrames.size() == 1)
                {
                    schedule(&self, 2 * dt, 1, 3 * dt);
                    schedule(&peer, 2 * dt, 1, 3 * dt);
                }
            };
            schedule(&peer, 16 * dt, AX_REPEAT_FOREVER, 0.0f);  // visited before self; active but not yet due
            schedule(&self, dt, AX_REPEAT_FOREVER, delay);
            for (frame = 1; frame <= 10; ++frame)
                scheduler.update(dt);

            // Both reset timers initialize (without firing) in frame 2, then fire together in frames 5 and 7.
            const std::vector<int> expectedSelf{2, 5, 7}, expectedPeer{5, 7};
            CHECK(selfFrames == expectedSelf);
            CHECK(peerFrames == expectedPeer);
            for (Target* target : {&self, &peer})
            {
                const bool active =
                    useSelector ? scheduler.isScheduled(selector, target) : scheduler.isScheduled("key", target);
                CHECK_FALSE(active);
            }
        }
    }

    TEST_CASE("unschedule_and_rehash")
    {
        auto* scheduler   = new Scheduler();
        int triggerTarget = 0;
        int victimTarget  = 1;
        std::vector<int> spawnedTargets(512, 0);
        int spawnedFired = 0;
        int victimFired  = 0;

        scheduler->schedule([&](float) { ++victimFired; }, &victimTarget, 0.0f, 0, 0.05f, false, "victim");
        scheduler->schedule([&](float) {
            scheduler->unscheduleAllForTarget(&victimTarget);
            scheduler->unschedule("trigger", &triggerTarget);
            for (size_t i = 0; i < spawnedTargets.size(); ++i)
            {
                scheduler->schedule([&](float) { ++spawnedFired; }, &spawnedTargets[i], 0.0f, 0, 0.0f, false,
                                    "spawned");
            }
        }, &triggerTarget, 0.0f, 0, 0.0f, false, "trigger");

        for (int f = 0; f < 10; ++f)
        {
            scheduler->update(0.02f);
        }

        CHECK_EQ(victimFired, 0);
        CHECK_EQ(spawnedFired, 512);

        scheduler->unscheduleAll();
        scheduler->release();
    }

    TEST_CASE("unschedule_all_fifo")
    {
        auto* scheduler = new Scheduler();
        int target      = 0;
        std::vector<int> releasedOrder;
        const std::array<const char*, 3> keys{"a", "b", "c"};

        for (int i = 0; i < 3; ++i)
        {
            auto guard = std::shared_ptr<int>(nullptr, [&releasedOrder, i](int*) { releasedOrder.push_back(i); });
            scheduler->schedule([guard](float) {}, &target, 1.0f, AX_REPEAT_FOREVER, 0.0f, false, keys[i]);
        }

        SUBCASE("outside update")
        {
            scheduler->unscheduleAllForTarget(&target);
        }
        SUBCASE("inside update callback")
        {
            int trigger = 1;
            scheduler->schedule([&](float) { scheduler->unscheduleAllForTarget(&target); }, &trigger, 0.0f, 0, 0.0f,
                                false, "trigger");
            scheduler->update(0.25f);
            scheduler->update(0.25f);
        }

        const std::vector<int> expected{0, 1, 2};
        CHECK(releasedOrder == expected);

        scheduler->unscheduleAll();
        scheduler->release();
    }
}
