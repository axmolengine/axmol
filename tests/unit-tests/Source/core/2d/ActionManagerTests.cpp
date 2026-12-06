/****************************************************************************
 Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).

 https://axmol.dev/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#include <doctest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

#include "2d/ActionEase.h"
#include "2d/ActionInstant.h"
#include "2d/ActionInterval.h"
#include "2d/ActionManager.h"
#include "2d/Node.h"

using namespace ax;

namespace
{

class CountingAction : public Action
{
public:
    explicit CountingAction(int* counter) : _counter(counter) {}

    bool isDone() const override { return false; }

    void step(float /*dt*/) override
    {
        if (_counter)
            ++(*_counter);
    }

private:
    int* _counter = nullptr;
};

class DestroyTrackingNode : public Node
{
public:
    explicit DestroyTrackingNode(int* destroyCount) : _destroyCount(destroyCount) {}

    ~DestroyTrackingNode() override
    {
        if (_destroyCount)
            ++(*_destroyCount);
    }

private:
    int* _destroyCount = nullptr;
};

Node* makeManagedNode(ActionManager* manager)
{
    auto* node = new Node();
    node->init();
    node->setActionManager(manager);
    node->onEnter();
    return node;
}

void releaseManagedNode(Node* node)
{
    node->onExit();
    node->release();
}

}  // namespace

TEST_SUITE("2d/ActionManager")
{
    TEST_CASE("batch_run_action_from_callfunc_stays_synchronized")
    {
        auto* manager = new ActionManager();
        std::array<Node*, 3> blocks{};
        for (int i = 0; i < 3; ++i)
        {
            blocks[i] = makeManagedNode(manager);
            blocks[i]->setPosition(static_cast<float>(i * 50), 300.0f);
        }

        int slidesFinished = 0;
        int currentFrame   = 0;
        std::array<int, 3> callbackFrames{-1, -1, -1};
        std::vector<int> callbackOrder;

        auto startFall = [&]() {
            for (int i = 0; i < 3; ++i)
            {
                const Vec2 end(blocks[i]->getPositionX(), 100.0f);
                auto* fall = Sequence::create(EaseQuadraticActionIn::create(MoveTo::create(0.5f, end)),
                                              CallFunc::create([&, i]() {
                                                  callbackFrames[i] = currentFrame;
                                                  callbackOrder.push_back(i);
                                              }),
                                              nullptr);
                blocks[i]->runAction(fall);
            }
        };

        for (int i = 0; i < 3; ++i)
        {
            auto* slide = Sequence::create(MoveBy::create(0.1f, Vec2(-20.0f, 0.0f)), CallFunc::create([&]() {
                                               if (++slidesFinished == 3)
                                                   startFall();
                                           }),
                                           nullptr);
            blocks[i]->runAction(slide);
        }

        constexpr float kDt = 1.0f / 60.0f;
        float maxYGap       = 0.0f;
        for (currentFrame = 1; currentFrame <= 80; ++currentFrame)
        {
            manager->update(kDt);
            const auto [minY, maxY] =
                std::minmax({blocks[0]->getPositionY(), blocks[1]->getPositionY(), blocks[2]->getPositionY()});
            maxYGap = std::max(maxYGap, maxY - minY);
        }

        CHECK(maxYGap <= 1e-4f);
        CHECK_EQ(callbackFrames[0], callbackFrames[1]);
        CHECK_EQ(callbackFrames[1], callbackFrames[2]);
        CHECK(callbackFrames[0] > 0);
        // blocks[0] and blocks[1] retired when their slides ended and were re-registered after blocks[2],
        // so FIFO target traversal order (matching Cocos2d-x 4.0 uthash) finishes in [2, 0, 1] order.
        const std::vector<int> expectedOrder{2, 0, 1};
        CHECK(callbackOrder == expectedOrder);

        for (auto* block : blocks)
        {
            CHECK(std::abs(block->getPositionY() - 100.0f) <= 1e-3f);
            releaseManagedNode(block);
        }
        manager->release();
    }

    TEST_CASE("batch_run_action_from_callfunc_with_persistent_background_action")
    {
        auto* manager = new ActionManager();
        std::array<Node*, 3> blocks{};
        for (int i = 0; i < 3; ++i)
        {
            blocks[i] = makeManagedNode(manager);
            blocks[i]->setPosition(static_cast<float>(i * 50), 300.0f);
        }

        // Keep blocks[0] permanently in ActionManager even after its slide ends.
        int bgSteps = 0;
        auto* bgAct = new CountingAction(&bgSteps);
        blocks[0]->runAction(bgAct);
        bgAct->release();

        int slidesFinished = 0;
        int currentFrame   = 0;
        std::array<int, 3> callbackFrames{-1, -1, -1};

        for (int i = 0; i < 3; ++i)
        {
            auto* slide = Sequence::create(MoveBy::create(0.1f, Vec2(-20.0f, 0.0f)), CallFunc::create([&]() {
                                               if (++slidesFinished == 3)
                                               {
                                                   for (int j = 0; j < 3; ++j)
                                                   {
                                                       const Vec2 end(blocks[j]->getPositionX(), 100.0f);
                                                       blocks[j]->runAction(Sequence::create(
                                                           EaseQuadraticActionIn::create(MoveTo::create(0.5f, end)),
                                                           CallFunc::create([&, j]() { callbackFrames[j] = currentFrame; }),
                                                           nullptr));
                                                   }
                                               }
                                           }),
                                           nullptr);
            blocks[i]->runAction(slide);
        }

        constexpr float kDt   = 1.0f / 60.0f;
        float maxYGap         = 0.0f;
        constexpr int kFrames = 80;
        for (currentFrame = 1; currentFrame <= kFrames; ++currentFrame)
        {
            manager->update(kDt);
            const auto [minY, maxY] =
                std::minmax({blocks[0]->getPositionY(), blocks[1]->getPositionY(), blocks[2]->getPositionY()});
            maxYGap = std::max(maxYGap, maxY - minY);
        }

        CHECK(maxYGap <= 1e-4f);
        CHECK_EQ(callbackFrames[0], callbackFrames[1]);
        CHECK_EQ(callbackFrames[1], callbackFrames[2]);
        CHECK(callbackFrames[0] > 0);
        // Background action must step exactly once per update() frame, never double-stepped by Wave 1.
        CHECK_EQ(bgSteps, kFrames);

        manager->removeAllActions();
        for (auto* block : blocks)
            releaseManagedNode(block);
        manager->release();
    }

    TEST_CASE("single_node_callfunc_chain_no_dead_frame_and_instant_same_frame")
    {
        auto* manager = new ActionManager();
        auto* node    = makeManagedNode(manager);
        node->setPosition(0.0f, 0.0f);

        constexpr float kDt = 0.1f;
        node->runAction(Sequence::create(
            MoveBy::create(kDt, Vec2(10.0f, 0.0f)),
            CallFunc::create([node, kDt]() {
                node->runAction(MoveBy::create(2.0f * kDt, Vec2(20.0f, 0.0f)));
                node->runAction(Hide::create());
            }),
            nullptr));

        // Frame 1: consumes _firstTick of outer Sequence (x = 0)
        manager->update(kDt);
        CHECK(std::abs(node->getPositionX() - 0.0f) <= 1e-4f);
        CHECK(node->isVisible());

        // Frame 2: outer MoveBy finishes at x = 10, CallFunc queues second MoveBy + Hide,
        // Wave 1 executes Hide (visible = false before render) and consumes second MoveBy's _firstTick.
        manager->update(kDt);
        CHECK(std::abs(node->getPositionX() - 10.0f) <= 1e-4f);
        CHECK_FALSE(node->isVisible());

        // Frame 3: second MoveBy must immediately advance by dt (no dead frame stall).
        manager->update(kDt);
        CHECK(std::abs(node->getPositionX() - 20.0f) <= 1e-4f);

        // Frame 4: second MoveBy completes at x = 30.
        manager->update(kDt);
        CHECK(std::abs(node->getPositionX() - 30.0f) <= 1e-4f);

        releaseManagedNode(node);
        manager->release();
    }

    TEST_CASE("rehash_and_pool_growth_inside_callfunc_is_safe")
    {
        auto* manager = new ActionManager();
        auto* trigger = makeManagedNode(manager);
        auto* victim  = makeManagedNode(manager);
        victim->setPosition(0.0f, 0.0f);

        std::vector<Node*> spawned;
        spawned.reserve(512);
        int spawnedDoneCount = 0;
        bool triggerReplaced = false;

        victim->runAction(MoveBy::create(1.0f, Vec2(100.0f, 0.0f)));
        trigger->runAction(Sequence::create(
            DelayTime::create(0.05f),
            CallFunc::create([&]() {
                victim->stopAllActions();
                // LogicTest pattern: stopAllActions + immediately runAction on self
                trigger->stopAllActions();
                trigger->runAction(Sequence::create(
                    DelayTime::create(0.05f), CallFunc::create([&]() { triggerReplaced = true; }), nullptr));

                // Insert many new targets to force multiple robin_map rehashes and pool reallocations
                for (int i = 0; i < 512; ++i)
                {
                    auto* n = makeManagedNode(manager);
                    spawned.push_back(n);
                    n->runAction(Sequence::create(
                        DelayTime::create(0.05f), CallFunc::create([&]() { ++spawnedDoneCount; }), nullptr));
                }
            }),
            nullptr));

        for (int f = 0; f < 10; ++f)
            manager->update(0.05f);

        CHECK(triggerReplaced);
        CHECK_EQ(spawnedDoneCount, 512);
        CHECK_EQ(manager->getNumberOfRunningActions(), 0);

        for (auto* n : spawned)
            releaseManagedNode(n);
        releaseManagedNode(victim);
        releaseManagedNode(trigger);
        manager->release();
    }

    TEST_CASE("removing_action_can_grow_pool_from_its_destructor")
    {
        struct OnDestroy : Action
        {
            std::function<void()> callback;
            ~OnDestroy() override { callback(); }
        };

        auto* manager = new ActionManager();
        auto* target  = makeManagedNode(manager);
        std::vector<Node*> spawned;
        int steps = 0;

        // Keep the slot live: destruction must see only the remaining sibling.
        auto* sibling = new CountingAction(&steps);
        target->runAction(sibling);
        sibling->release();
        auto* removed = new OnDestroy();
        removed->callback = [&] {
            CHECK_EQ(manager->getNumberOfRunningActionsInTarget(target), 1);
            for (int i = 0; i < 64; ++i)
            {
                auto* node = makeManagedNode(manager);
                spawned.push_back(node);
                auto* action = new CountingAction(&steps);
                node->runAction(action);
                action->release();
            }
        };
        target->runAction(removed);
        removed->release();  // the manager now owns the last reference
        target->stopAction(removed);

        CHECK_EQ(spawned.size(), size_t{64});
        manager->update(0.016f);
        CHECK_EQ(steps, 65);
        manager->removeAllActions();
        for (auto* node : spawned)
            releaseManagedNode(node);
        releaseManagedNode(target);
        manager->release();
    }

    TEST_CASE("orphan_node_stop_all_actions_reentrancy")
    {
        auto* manager = new ActionManager();

        // Case 1: orphan node (refCount == 1) stopped outside update() -> ~Node() re-enters stopAllActions()
        int destroyed1 = 0;
        auto* orphan1  = new DestroyTrackingNode(&destroyed1);
        orphan1->init();
        orphan1->setActionManager(manager);
        orphan1->runAction(MoveBy::create(1.0f, Vec2(10.0f, 0.0f)));
        orphan1->release();  // refCount is now 1, held solely by ActionManager
        CHECK_EQ(destroyed1, 0);

        orphan1->stopAllActions();
        CHECK_EQ(destroyed1, 1);
        CHECK_EQ(manager->getNumberOfRunningActions(), 0);

        // Case 2: orphan node (refCount == 1) evicted inside update() (Issue #14050)
        int destroyed2 = 0;
        auto* orphan2  = new DestroyTrackingNode(&destroyed2);
        orphan2->init();
        orphan2->setActionManager(manager);
        orphan2->runAction(MoveBy::create(1.0f, Vec2(10.0f, 0.0f)));
        orphan2->release();
        CHECK_EQ(destroyed2, 0);

        manager->update(0.016f);
        CHECK_EQ(destroyed2, 1);
        CHECK_EQ(manager->getNumberOfRunningActions(), 0);

        manager->release();
    }

    TEST_CASE("pause_all_running_actions_preserves_pre_paused_targets")
    {
        auto* manager = new ActionManager();
        auto* nodeA   = makeManagedNode(manager);
        auto* nodeB   = makeManagedNode(manager);
        nodeA->setPosition(0.0f, 0.0f);
        nodeB->setPosition(0.0f, 0.0f);

        nodeA->runAction(MoveBy::create(1.0f, Vec2(100.0f, 0.0f)));
        nodeB->runAction(MoveBy::create(1.0f, Vec2(100.0f, 0.0f)));
        manager->pauseTarget(nodeA);

        auto pausedTargets = manager->pauseAllRunningActions();
        CHECK((pausedTargets.size() == 1 && pausedTargets.at(0) == nodeB));

        manager->resumeTargets(pausedTargets);
        manager->update(0.1f);
        manager->update(0.1f);

        CHECK(std::abs(nodeA->getPositionX() - 0.0f) <= 1e-4f);
        CHECK(nodeB->getPositionX() > 0.0f);

        manager->removeAllActions();
        releaseManagedNode(nodeA);
        releaseManagedNode(nodeB);
        manager->release();
    }

    TEST_CASE("self_rescheduling_callfunc_respects_wave_limit")
    {
        auto* manager = new ActionManager();
        auto* node    = makeManagedNode(manager);

        int calls = 0;
        std::function<void()> scheduleNext;
        scheduleNext = [&]() {
            ++calls;
            if (calls < 20)
                node->runAction(CallFunc::create(scheduleNext));
        };

        node->runAction(CallFunc::create(scheduleNext));

        // First update runs Wave 0 + up to kMaxSameFrameWaves (8) extra waves -> bounded, no hang.
        manager->update(0.016f);
        CHECK(calls > 1);
        CHECK(calls < 20);

        // Subsequent frames seamlessly drain the remaining actions without losing any.
        manager->update(0.016f);
        manager->update(0.016f);
        CHECK_EQ(calls, 20);
        CHECK_EQ(manager->getNumberOfRunningActions(), 0);

        releaseManagedNode(node);
        manager->release();
    }
}
