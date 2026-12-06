/****************************************************************************
Copyright (c) 2008-2010 Ricardo Quesada
Copyright (c) 2009      Valentin Milea
Copyright (c) 2010-2012 cocos2d-x.org
Copyright (c) 2011      Zynga Inc.
Copyright (c) 2013-2016 Chukong Technologies Inc.
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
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

#include "2d/ActionManager.h"
#include "2d/Node.h"
#include "2d/Action.h"
#include "base/Scheduler.h"
#include "base/Macros.h"

namespace ax
{
//
// singleton stuff
//

ActionManager::ActionManager() = default;

ActionManager::~ActionManager()
{
    AXLOGV("deallocing ActionManager: {}", fmt::ptr(this));

    removeAllActions();
    flushDeadSlots();
}

// private
uint32_t ActionManager::allocateTargetSlot(Node* target, bool paused)
{
    uint32_t slotIdx;
    if (_freeHead != kInvalidIndex)
    {
        slotIdx   = _freeHead;
        _freeHead = _pool[slotIdx].next;
    }
    else
    {
        slotIdx = static_cast<uint32_t>(_pool.size());
        _pool.emplace_back();
    }

    auto& slot                 = _pool[slotIdx];
    slot.target                = target;
    slot.currentAction         = nullptr;
    slot.actionIndex           = 0;
    slot.currentActionSalvaged = false;
    slot.paused                = paused;
    slot.wavePending           = false;
    slot.prev                  = _tail;
    slot.next                  = kInvalidIndex;

    if (_tail != kInvalidIndex)
        _pool[_tail].next = slotIdx;
    else
        _head = slotIdx;
    _tail = slotIdx;

    _targetMap.emplace(target, slotIdx);
    target->retain();

    return slotIdx;
}

void ActionManager::unlinkAndFreeSlot(uint32_t slotIdx)
{
    auto& slot = _pool[slotIdx];
    if (slot.prev != kInvalidIndex)
        _pool[slot.prev].next = slot.next;
    else
        _head = slot.next;

    if (slot.next != kInvalidIndex)
        _pool[slot.next].prev = slot.prev;
    else
        _tail = slot.prev;

    slot.target                = nullptr;
    slot.currentAction         = nullptr;
    slot.actionIndex           = 0;
    slot.currentActionSalvaged = false;
    slot.paused                = false;
    slot.wavePending           = false;
    slot.actions.clear();
    slot.actionWaves.clear();
    slot.prev = kInvalidIndex;
    slot.next = _freeHead;
    _freeHead = slotIdx;
}

void ActionManager::retireTargetSlot(uint32_t slotIdx)
{
    auto& slot   = _pool[slotIdx];
    Node* target = slot.target;
    if (target == nullptr)
        return;

    // Remove from lookup map first so re-entrant calls (e.g. ~Node() -> stopAllActions())
    // immediately observe the target as absent.
    _targetMap.erase(target);
    slot.target      = nullptr;
    slot.wavePending = false;

    Vector<Action*> actionsToRelease = std::move(slot.actions);
    slot.actionWaves.clear();

    if (_updateDepth > 0)
    {
        // Keep the slot in the intrusive index list as a tombstone until outermost update() exits,
        // and defer target->release() so active callbacks/cleanup on the stack keep target alive.
        _deadSlots.push_back(slotIdx);
        _deferredReleaseNodes.push_back(target);
    }
    else
    {
        unlinkAndFreeSlot(slotIdx);
        actionsToRelease.clear();
        target->release();
    }
}

void ActionManager::removeTargetSlot(uint32_t slotIdx)
{
    auto& slot = _pool[slotIdx];
    if (slot.currentAction != nullptr && !slot.currentActionSalvaged && slot.actions.contains(slot.currentAction))
    {
        slot.currentAction->retain();
        slot.currentActionSalvaged = true;
    }

    retireTargetSlot(slotIdx);
}

void ActionManager::flushDeadSlots()
{
    if (!_deadSlots.empty())
    {
        for (uint32_t slotIdx : _deadSlots)
        {
            unlinkAndFreeSlot(slotIdx);
        }
        _deadSlots.clear();
    }

    if (!_deferredReleaseNodes.empty())
    {
        axstd::pod_vector<Node*> nodesToRelease;
        nodesToRelease.swap(_deferredReleaseNodes);
        for (Node* node : nodesToRelease)
        {
            node->release();
        }
    }
}

void ActionManager::reserveActionCapacity(ActionHandle& element)
{
    // 4 actions per Node by default
    if (!element.actions.capacity())
    {
        element.actions.reserve(4);
        element.actionWaves.reserve(4);
    }
    else if (element.actions.size() == element.actions.capacity())
    {
        const auto newCap = element.actions.size() * 2;
        element.actions.reserve(newCap);
        element.actionWaves.reserve(static_cast<size_t>(newCap));
    }
}

bool ActionManager::removeActionAtIndex(ssize_t index, uint32_t slotIdx)
{
    auto& slot     = _pool[slotIdx];
    Action* action = slot.actions[index];

    if (action == slot.currentAction && (!slot.currentActionSalvaged))
    {
        slot.currentAction->retain();
        slot.currentActionSalvaged = true;
    }

    // update actionIndex in case we are in tick. looping over the actions
    if (slot.actionIndex >= index)
    {
        slot.actionIndex--;
    }

    // Hold a reference across Vector::erase(index), which calls release() before _data.erase(),
    // so ~Action() cannot observe mismatched actions/actionWaves or re-enter mid-erase.
    action->retain();
    slot.actionWaves.erase(slot.actionWaves.begin() + index);
    slot.actions.erase(index);

    bool retired          = false;
    Node* targetToRelease = nullptr;
    if (_pool[slotIdx].target != nullptr && _pool[slotIdx].actions.empty())
    {
        retired = true;
        if (_updateDepth == 0)
        {
            targetToRelease = _pool[slotIdx].target;
            targetToRelease->retain();
        }
        retireTargetSlot(slotIdx);
    }

    action->release();
    if (targetToRelease != nullptr)
    {
        targetToRelease->release();
    }
    return retired;
}

// pause / resume

void ActionManager::pauseTarget(Node* target)
{
    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
    {
        _pool[it->second].paused = true;
    }
}

void ActionManager::resumeTarget(Node* target)
{
    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
    {
        _pool[it->second].paused = false;
    }
}

Vector<Node*> ActionManager::pauseAllRunningActions()
{
    Vector<Node*> idsWithActions;

    for (uint32_t idx = _head; idx != kInvalidIndex; idx = _pool[idx].next)
    {
        auto& slot = _pool[idx];
        if (slot.target != nullptr && !slot.paused)
        {
            slot.paused = true;
            idsWithActions.pushBack(slot.target);
        }
    }

    return idsWithActions;
}

void ActionManager::resumeTargets(const Vector<Node*>& targetsToResume)
{
    for (const auto& node : targetsToResume)
    {
        this->resumeTarget(node);
    }
}

// run

void ActionManager::addAction(Action* action, Node* target, bool paused)
{
    AXASSERT(action != nullptr, "action can't be nullptr!");
    AXASSERT(target != nullptr, "target can't be nullptr!");
    if (action == nullptr || target == nullptr)
        return;

    uint32_t slotIdx;
    auto it = _targetMap.find(target);
    if (it == _targetMap.end())
    {
        slotIdx = allocateTargetSlot(target, paused);
    }
    else
    {
        slotIdx = it->second;
    }

    auto& actionHandle = _pool[slotIdx];
    reserveActionCapacity(actionHandle);

    AXASSERT(!actionHandle.actions.contains(action), "action already be added!");
    actionHandle.actions.pushBack(action);
    actionHandle.actionWaves.push_back(_nextWave);

    if (_updateDepth > 0 && !actionHandle.wavePending)
    {
        actionHandle.wavePending = true;
        _pendingTargets.push_back(slotIdx);
    }

    action->startWithTarget(target);
}

// remove

void ActionManager::removeAllActions()
{
    if (_updateDepth == 0)
    {
        while (_head != kInvalidIndex)
        {
            removeTargetSlot(_head);
        }
    }
    else
    {
        for (uint32_t idx = _head; idx != kInvalidIndex; idx = _pool[idx].next)
        {
            if (_pool[idx].target != nullptr)
                removeTargetSlot(idx);
        }
    }
}

void ActionManager::removeAllActionsFromTarget(Node* target)
{
    // explicit null handling
    if (target == nullptr)
    {
        return;
    }

    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
        removeTargetSlot(it->second);
}

void ActionManager::removeAction(Action* action)
{
    // explicit null handling
    if (action == nullptr)
    {
        return;
    }

    Object* target = action->getOriginalTarget();
    auto it        = _targetMap.find(static_cast<Node*>(target));
    if (it != _targetMap.end())
    {
        const uint32_t slotIdx = it->second;
        auto i                 = _pool[slotIdx].actions.getIndex(action);
        if (i != AX_INVALID_INDEX)
        {
            removeActionAtIndex(i, slotIdx);
        }
    }
}

void ActionManager::removeActionByTag(int tag, Node* target)
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");
    AXASSERT(target != nullptr, "target can't be nullptr!");
    if (target == nullptr)
    {
        return;
    }

    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
    {
        const uint32_t slotIdx = it->second;
        auto& element          = _pool[slotIdx];
        auto limit             = element.actions.size();
        for (ssize_t i = 0; i < limit; ++i)
        {
            Action* action = element.actions[i];

            if (action->getTag() == tag && action->getOriginalTarget() == target)
            {
                removeActionAtIndex(i, slotIdx);
                break;
            }
        }
    }
}

void ActionManager::removeAllActionsByTag(int tag, Node* target)
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");
    AXASSERT(target != nullptr, "target can't be nullptr!");
    if (target == nullptr)
    {
        return;
    }

    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
    {
        const uint32_t slotIdx = it->second;
        for (ssize_t i = 0; _pool[slotIdx].target == target && i < _pool[slotIdx].actions.size();)
        {
            Action* action = _pool[slotIdx].actions[i];

            if (action->getTag() == tag && action->getOriginalTarget() == target)
            {
                if (removeActionAtIndex(i, slotIdx))
                    break;
            }
            else
            {
                ++i;
            }
        }
    }
}

void ActionManager::removeActionsByFlags(unsigned int flags, Node* target)
{
    if (flags == 0)
    {
        return;
    }
    AXASSERT(target != nullptr, "target can't be nullptr!");
    if (target == nullptr)
    {
        return;
    }

    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
    {
        const uint32_t slotIdx = it->second;
        for (ssize_t i = 0; _pool[slotIdx].target == target && i < _pool[slotIdx].actions.size();)
        {
            Action* action = _pool[slotIdx].actions[i];

            if ((action->getFlags() & flags) != 0 && action->getOriginalTarget() == target)
            {
                if (removeActionAtIndex(i, slotIdx))
                    break;
            }
            else
            {
                ++i;
            }
        }
    }
}

// get

Action* ActionManager::getActionByTag(int tag, const Node* target) const
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");

    auto it = _targetMap.find(target);
    if (it != _targetMap.end())
    {
        const auto& actions = _pool[it->second].actions;
        if (!actions.empty())
        {
            for (auto action : actions)
            {
                if (action->getTag() == tag)
                    return action;
            }
        }
    }

    return nullptr;
}

ssize_t ActionManager::getNumberOfRunningActionsInTarget(const Node* target) const
{
    auto it = _targetMap.find(target);
    return (it != _targetMap.end()) ? _pool[it->second].actions.size() : 0;
}

size_t ActionManager::getNumberOfRunningActionsInTargetByTag(const Node* target, int tag)
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");

    auto it = _targetMap.find(target);
    if (it == _targetMap.end())
        return 0;

    const auto& actions = _pool[it->second].actions;

    if (actions.empty())
        return 0;

    size_t count = 0;
    for (auto action : actions)
    {
        if (action->getTag() == tag)
            ++count;
    }

    return count;
}

ssize_t ActionManager::getNumberOfRunningActions() const
{
    ssize_t count = 0;
    for (uint32_t idx = _head; idx != kInvalidIndex; idx = _pool[idx].next)
    {
        const auto& slot = _pool[idx];
        if (slot.target != nullptr)
            count += slot.actions.size();
    }
    return count;
}

// main loop

void ActionManager::stepTargetSlot(uint32_t slotIdx, float dt, uint32_t execWave, bool exactWave)
{
    // The 'actions' array and '_pool' may change while inside this loop, so always re-index via slotIdx.
    for (_pool[slotIdx].actionIndex = 0; _pool[slotIdx].target != nullptr && !_pool[slotIdx].paused &&
                                         _pool[slotIdx].actionIndex < static_cast<int>(_pool[slotIdx].actions.size());
         ++_pool[slotIdx].actionIndex)
    {
        auto& slot       = _pool[slotIdx];
        const uint32_t w = slot.actionWaves[slot.actionIndex];
        if (exactWave ? (w != execWave) : (w > execWave))
        {
            continue;
        }

        Action* action = slot.actions[slot.actionIndex];
        if (action == nullptr)
        {
            continue;
        }

        slot.currentAction         = action;
        slot.currentActionSalvaged = false;

        action->step(dt);

        auto& slotAfter = _pool[slotIdx];
        if (slotAfter.currentActionSalvaged)
        {
            // The currentAction told the node to remove it. To prevent the action from
            // accidentally deallocating itself before finishing its step, we retained
            // it. Now that step is done, it's safe to release it.
            slotAfter.currentAction->release();
        }
        else if (slotAfter.target != nullptr && action->isDone())
        {
            action->stop();

            auto& slotPostStop = _pool[slotIdx];
            if (slotPostStop.currentActionSalvaged)
            {
                slotPostStop.currentAction->release();
            }
            else if (slotPostStop.target != nullptr)
            {
                // Make currentAction nullptr to prevent removeActionAtIndex from salvaging it.
                slotPostStop.currentAction = nullptr;
                const auto idxToRemove     = slotPostStop.actions.getIndex(action);
                if (idxToRemove != AX_INVALID_INDEX)
                {
                    removeActionAtIndex(idxToRemove, slotIdx);
                }
            }
        }

        _pool[slotIdx].currentAction = nullptr;
    }
}

void ActionManager::update(float dt)
{
    if (_updateDepth == 0 && _nextWave >= 0xFFFFFF00u)
    {
        for (auto& slot : _pool)
        {
            for (auto& w : slot.actionWaves)
                w = 0;
        }
        _nextWave = 1;
    }

    ++_updateDepth;

    // Wave 0: step all actions registered before this update()
    const uint32_t wave0     = _nextWave++;
    const uint32_t wave0Tail = _tail;
    for (uint32_t idx = _head; idx != kInvalidIndex;)
    {
        const bool atWave0Tail = (idx == wave0Tail);
        if (_pool[idx].target != nullptr)
        {
            stepTargetSlot(idx, dt, wave0, false);

            // only delete target if no actions remain or no external owner references it (issues #481, #14050)
            if (_pool[idx].target != nullptr &&
                (_pool[idx].actions.empty() || _pool[idx].target->getReferenceCount() == 1))
            {
                retireTargetSlot(idx);
            }
        }
        if (atWave0Tail)
            break;
        idx = _pool[idx].next;
    }

    // Wave 1..K: drain actions added during update() within the same frame so batches synchronize
    // regardless of target traversal order, without delaying _firstTick or ActionInstant to next frame.
    uint32_t extraWaves = 0;
    while (!_pendingTargets.empty() && extraWaves < kMaxSameFrameWaves)
    {
        ++extraWaves;
        axstd::pod_vector<uint32_t> waveTargets;
        waveTargets.swap(_pendingTargets);

        for (uint32_t idx : waveTargets)
        {
            _pool[idx].wavePending = false;
        }

        const uint32_t execWave = _nextWave++;
        for (uint32_t idx : waveTargets)
        {
            if (_pool[idx].target != nullptr)
            {
                stepTargetSlot(idx, dt, execWave, true);
                if (_pool[idx].target != nullptr &&
                    (_pool[idx].actions.empty() || _pool[idx].target->getReferenceCount() == 1))
                {
                    retireTargetSlot(idx);
                }
            }
        }
    }

    if (!_pendingTargets.empty())
    {
        AXLOGW("ActionManager::update reached max same-frame wave limit ({}); remaining newly added actions "
               "will start on the next frame.",
               kMaxSameFrameWaves);
        for (uint32_t idx : _pendingTargets)
        {
            _pool[idx].wavePending = false;
        }
        _pendingTargets.clear();
    }

    if (--_updateDepth == 0)
    {
        flushDeadSlots();
    }
}

}  // namespace ax
