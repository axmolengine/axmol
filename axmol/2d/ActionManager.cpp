/****************************************************************************
Copyright (c) 2008-2010 Ricardo Quesada
Copyright (c) 2009      Valentin Milea
Copyright (c) 2010-2012 cocos2d-x.org
Copyright (c) 2011      Zynga Inc.
Copyright (c) 2013-2016 Chukong Technologies Inc.
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#include "axmol/2d/ActionManager.h"
#include "axmol/scene/Node.h"
#include "axmol/2d/Action.h"
#include "axmol/base/Macros.h"

#include <utility>

namespace ax
{

namespace
{
ssize_t findActionIndex(const ActionHandle& slot, const Action* action)
{
    for (size_t i = 0; i < slot.actions.size(); ++i)
    {
        if (slot.actions[i].action.get() == action)
            return static_cast<ssize_t>(i);
    }
    return -1;
}
}  // namespace

//
// singleton stuff
//

ActionManager::ActionManager() = default;

ActionManager::~ActionManager()
{
    AXLOGV("deallocing ActionManager: {}", fmt::ptr(this));

    removeAllActions();
    _targets.flushDeadSlots();
    releaseDeferredNodes();
}

// private

void ActionManager::retireTargetSlot(uint32_t slotIdx)
{
    auto& slot = _targets[slotIdx];
    if (slot.target == nullptr)
        return;

    if (slot.currentAction != nullptr && !slot.currentActionSalvaged && findActionIndex(slot, slot.currentAction) >= 0)
    {
        slot.currentAction->retain();
        slot.currentActionSalvaged = true;
    }

    auto actionsToRelease         = std::move(slot.actions);
    Node* target                  = _targets.retire(slotIdx);
    const bool deferTargetRelease = _targets.isUpdating();
    if (deferTargetRelease)
    {
        // Defer target->release() so active callbacks/cleanup on the stack keep target alive.
        _deferredReleaseNodes.push_back(target);
    }

    // Release in registration order; std::vector destruction order is reverse on libc++.
    for (auto& entry : actionsToRelease)
        entry.action.reset();

    if (!deferTargetRelease)
        target->release();
}

void ActionManager::releaseDeferredNodes()
{
    if (_deferredReleaseNodes.empty())
        return;

    tlx::pod_vector<Node*> nodesToRelease;
    nodesToRelease.swap(_deferredReleaseNodes);
    for (Node* node : nodesToRelease)
        node->release();
}

void ActionManager::reserveActionCapacity(ActionHandle& element)
{
    // 4 actions per Node by default
    if (element.actions.capacity() == 0)
        element.actions.reserve(4);
    else if (element.actions.size() == element.actions.capacity())
        element.actions.reserve(element.actions.size() * 2);
}

bool ActionManager::removeActionAtIndex(ssize_t index, uint32_t slotIdx)
{
    auto& slot     = _targets[slotIdx];
    Action* action = slot.actions[index].action.get();

    if (action == slot.currentAction && !slot.currentActionSalvaged)
    {
        slot.currentAction->retain();
        slot.currentActionSalvaged = true;
    }

    // update actionIndex in case we are in tick, looping over the actions
    if (slot.actionIndex >= index)
        --slot.actionIndex;

    // Declare targetGuard before removed so ~Action() runs before ~Node() on retirement.
    RefPtr<Node> targetGuard;
    // Move out before vector::erase() so ~Action() cannot run while entries are shifting.
    RefPtr<Action> removed = std::move(slot.actions[index].action);
    slot.actions.erase(slot.actions.begin() + index);

    const bool retired = slot.actions.empty();
    if (retired)
    {
        if (!_targets.isUpdating())
            targetGuard = slot.target;
        retireTargetSlot(slotIdx);
    }

    return retired;
}

// pause / resume

void ActionManager::pauseTarget(Node* target)
{
    if (auto slotIdx = _targets.find(target); slotIdx != kInvalidIndex)
        _targets[slotIdx].paused = true;
}

void ActionManager::resumeTarget(Node* target)
{
    if (auto slotIdx = _targets.find(target); slotIdx != kInvalidIndex)
        _targets[slotIdx].paused = false;
}

Vector<Node*> ActionManager::pauseAllRunningActions()
{
    Vector<Node*> idsWithActions;
    _targets.forEachLive([&idsWithActions](ActionHandle& slot) {
        if (!slot.paused)
        {
            slot.paused = true;
            idsWithActions.pushBack(slot.target);
        }
    });
    return idsWithActions;
}

void ActionManager::resumeTargets(const Vector<Node*>& targetsToResume)
{
    for (const auto& node : targetsToResume)
        this->resumeTarget(node);
}

// run

void ActionManager::addAction(Action* action, Node* target, bool paused)
{
    AXASSERT(action != nullptr, "action can't be nullptr!");
    AXASSERT(target != nullptr, "target can't be nullptr!");
    if (action == nullptr || target == nullptr)
        return;

    auto slotIdx = _targets.find(target);
    if (slotIdx == kInvalidIndex)
    {
        slotIdx = _targets.allocate(target, paused);
        target->retain();
    }

    auto& actionHandle = _targets[slotIdx];
    reserveActionCapacity(actionHandle);

    AXASSERT(findActionIndex(actionHandle, action) < 0, "action already be added!");
    actionHandle.actions.push_back({RefPtr<Action>(action), _targets.nextWave()});
    _targets.queueForNextWave(slotIdx);

    action->startWithTarget(target);
}

// remove

void ActionManager::removeAllActions()
{
    _targets.removeAll([this](uint32_t slotIdx) { retireTargetSlot(slotIdx); });
}

void ActionManager::removeAllActionsFromTarget(Node* target)
{
    if (target == nullptr)
        return;

    if (auto slotIdx = _targets.find(target); slotIdx != kInvalidIndex)
        retireTargetSlot(slotIdx);
}

void ActionManager::removeAction(Action* action)
{
    if (action == nullptr)
        return;

    auto target = static_cast<Node*>(action->getOriginalTarget());
    if (auto slotIdx = _targets.find(target); slotIdx != kInvalidIndex)
    {
        if (auto i = findActionIndex(_targets[slotIdx], action); i >= 0)
            removeActionAtIndex(i, slotIdx);
    }
}

template <class MatchFn>
void ActionManager::removeActionsMatching(Node* target, const MatchFn& matchFn, bool onlyFirst)
{
    AXASSERT(target != nullptr, "target can't be nullptr!");
    if (target == nullptr)
        return;

    const auto slotIdx = _targets.find(target);
    if (slotIdx == kInvalidIndex)
        return;

    // Removing an action can invoke its destructor, so re-read the slot by index.
    for (ssize_t i = 0;
         _targets[slotIdx].target == target && i < static_cast<ssize_t>(_targets[slotIdx].actions.size());)
    {
        auto action = _targets[slotIdx].actions[i].action.get();
        if (matchFn(action) && action->getOriginalTarget() == target)
        {
            if (removeActionAtIndex(i, slotIdx) || onlyFirst)
                break;
        }
        else
        {
            ++i;
        }
    }
}

void ActionManager::removeActionByTag(int tag, Node* target)
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");
    removeActionsMatching(target, [tag](const Action* action) { return action->getTag() == tag; }, true);
}

void ActionManager::removeAllActionsByTag(int tag, Node* target)
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");
    removeActionsMatching(target, [tag](const Action* action) { return action->getTag() == tag; });
}

void ActionManager::removeActionsByFlags(unsigned int flags, Node* target)
{
    if (flags != 0)
        removeActionsMatching(target, [flags](const Action* action) { return (action->getFlags() & flags) != 0; });
}

// get

Action* ActionManager::getActionByTag(int tag, const Node* target) const
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");

    if (auto slotIdx = _targets.find(target); slotIdx != kInvalidIndex)
    {
        for (const auto& entry : _targets[slotIdx].actions)
        {
            if (entry.action->getTag() == tag)
                return entry.action.get();
        }
    }

    return nullptr;
}

ssize_t ActionManager::getNumberOfRunningActionsInTarget(const Node* target) const
{
    const auto slotIdx = _targets.find(target);
    return slotIdx != kInvalidIndex ? static_cast<ssize_t>(_targets[slotIdx].actions.size()) : 0;
}

size_t ActionManager::getNumberOfRunningActionsInTargetByTag(const Node* target, int tag)
{
    AXASSERT(tag != Action::INVALID_TAG, "Invalid tag value!");

    const auto slotIdx = _targets.find(target);
    if (slotIdx == kInvalidIndex)
        return 0;

    size_t count = 0;
    for (const auto& entry : _targets[slotIdx].actions)
    {
        if (entry.action->getTag() == tag)
            ++count;
    }

    return count;
}

ssize_t ActionManager::getNumberOfRunningActions() const
{
    ssize_t count = 0;
    _targets.forEachLive([&count](const ActionHandle& slot) { count += static_cast<ssize_t>(slot.actions.size()); });
    return count;
}

// main loop

void ActionManager::stepTargetSlot(uint32_t slotIdx, float dt, uint32_t execWave, bool exactWave)
{
    // The 'actions' array and pool may change while inside this loop, so always re-index via slotIdx.
    for (_targets[slotIdx].actionIndex = 0;
         _targets[slotIdx].target != nullptr && !_targets[slotIdx].paused &&
         _targets[slotIdx].actionIndex < static_cast<int>(_targets[slotIdx].actions.size());
         ++_targets[slotIdx].actionIndex)
    {
        auto& slot        = _targets[slotIdx];
        const auto& entry = slot.actions[slot.actionIndex];
        if (exactWave ? (entry.wave != execWave) : (entry.wave > execWave))
            continue;

        Action* action             = entry.action.get();
        slot.currentAction         = action;
        slot.currentActionSalvaged = false;

        action->step(dt);

        auto& slotAfter = _targets[slotIdx];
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

            auto& slotPostStop = _targets[slotIdx];
            if (slotPostStop.currentActionSalvaged)
            {
                slotPostStop.currentAction->release();
            }
            else if (slotPostStop.target != nullptr)
            {
                // Make currentAction nullptr to prevent removeActionAtIndex from salvaging it.
                slotPostStop.currentAction = nullptr;
                if (auto idxToRemove = findActionIndex(slotPostStop, action); idxToRemove >= 0)
                    removeActionAtIndex(idxToRemove, slotIdx);
            }
        }

        _targets[slotIdx].currentAction = nullptr;
    }

    // Retire targets no longer owned outside the manager (issue #14050).
    if (auto target = _targets[slotIdx].target; target != nullptr && target->getReferenceCount() == 1)
        retireTargetSlot(slotIdx);
}

void ActionManager::update(float dt)
{
    AX_PROFILER_ZONE_SCOPED;

    const bool hitWaveLimit = _targets.runWaves(
        [](ActionHandle& slot) {
            for (auto& entry : slot.actions)
                entry.wave = 0;
        },
        [this, dt](uint32_t slotIdx, uint32_t execWave, bool exactWave) {
            stepTargetSlot(slotIdx, dt, execWave, exactWave);
        });

    if (hitWaveLimit)
    {
        AXLOGW(
            "ActionManager::update reached max same-frame wave limit ({}); remaining newly added actions "
            "will start on the next frame.",
            TargetPool::kMaxSameFrameWaves);
    }

    if (!_targets.isUpdating())
        releaseDeferredNodes();
}

}  // namespace ax
