/****************************************************************************
Copyright (c) 2008-2010 Ricardo Quesada
Copyright (c) 2010-2012 cocos2d-x.org
Copyright (c) 2011      Zynga Inc.
Copyright (c) 2013-2016 Chukong Technologies Inc.
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#include "axmol/base/Scheduler.h"
#include "axmol/base/Macros.h"
#include "axmol/base/Director.h"
#include "axmol/base/ScriptSupport.h"

#include <utility>

namespace ax
{

// implementation Timer

Timer::Timer()
    : _scheduler(nullptr)
    , _elapsed(-1)
    , _runForever(false)
    , _useDelay(false)
    , _timesExecuted(0)
    , _repeat(0)
    , _delay(0.0f)
    , _interval(0.0f)
    , _aborted(false)
{}

void Timer::setupTimerWithInterval(float seconds, unsigned int repeat, float delay)
{
    _elapsed       = -1;
    _interval      = seconds;
    _delay         = delay;
    _useDelay      = (_delay > 0.0f) ? true : false;
    _repeat        = repeat;
    _runForever    = (_repeat == AX_REPEAT_FOREVER) ? true : false;
    _timesExecuted = 0;
}

void Timer::update(float dt)
{
    if (_elapsed == -1)
    {
        _elapsed       = 0;
        _timesExecuted = 0;
        return;
    }

    // accumulate elapsed time
    _elapsed += dt;

    // deal with delay
    if (_useDelay)
    {
        if (_elapsed < _delay)
        {
            return;
        }
        _timesExecuted += 1;  // important to increment before call trigger
        trigger(_delay);
        // A callback may cancel this timer or reinitialize it (_elapsed == -1).
        // Do not advance the new schedule or cancel its same-key replacement.
        if (_aborted || _elapsed == -1)
            return;
        _elapsed  = _elapsed - _delay;
        _useDelay = false;
        // after delay, the rest time should compare with interval
        if (isExhausted())
        {  // unschedule timer
            cancel();
            return;
        }
    }

    // if _interval == 0, should trigger once every frame
    float interval = (_interval > 0) ? _interval : _elapsed;
    while ((_elapsed >= interval) && !_aborted)
    {
        _timesExecuted += 1;  // important to increment before call trigger
        trigger(interval);
        if (_aborted || _elapsed == -1)
            return;
        _elapsed -= interval;

        if (isExhausted())
        {
            cancel();
            break;
        }

        if (_elapsed <= 0.f)
        {
            break;
        }
    }
}

bool Timer::isExhausted() const
{
    return !_runForever && _timesExecuted > _repeat;
}

// TimerTargetSelector

TimerTargetSelector::TimerTargetSelector() : _target(nullptr), _selector(nullptr) {}

bool TimerTargetSelector::initWithSelector(Scheduler* scheduler,
                                           SEL_SCHEDULE selector,
                                           Object* target,
                                           float seconds,
                                           unsigned int repeat,
                                           float delay)
{
    _scheduler = scheduler;
    _target    = target;
    _selector  = selector;
    setupTimerWithInterval(seconds, repeat, delay);
    return true;
}

void TimerTargetSelector::trigger(float dt)
{
    if (_target && _selector)
    {
        (_target->*_selector)(dt);
    }
}

void TimerTargetSelector::cancel()
{
    _scheduler->unschedule(_selector, _target);
}

// TimerTargetCallback

TimerTargetCallback::TimerTargetCallback() : _target(nullptr), _callback(nullptr) {}

bool TimerTargetCallback::initWithCallback(Scheduler* scheduler,
                                           const SchedulerFunc& callback,
                                           void* target,
                                           std::string_view key,
                                           float seconds,
                                           unsigned int repeat,
                                           float delay)
{
    _scheduler = scheduler;
    _target    = target;
    _key       = key;       // Own the key before copying user code that may invalidate its string_view.
    _callback  = callback;
    setupTimerWithInterval(seconds, repeat, delay);
    return true;
}

void TimerTargetCallback::trigger(float dt)
{
    if (_callback)
    {
        _callback(dt);
    }
}

void TimerTargetCallback::cancel()
{
    _scheduler->unschedule(_key, _target);
}

#if AX_ENABLE_SCRIPT_BINDING

// TimerScriptHandler

bool TimerScriptHandler::initWithScriptHandler(int handler, float seconds)
{
    _callback      = {};
    _scriptHandler = handler;
    _elapsed       = -1;
    _interval      = seconds;

    return true;
}

bool TimerScriptHandler::initWithCallback(const SchedulerFunc& callback, float seconds)
{
    _scriptHandler = 0;
    _callback      = callback;
    _elapsed       = -1;
    _interval      = seconds;
    return true;
}

void TimerScriptHandler::trigger(float dt)
{
    if (_callback)
    {
        _callback(dt);
    }
    else if (0 != _scriptHandler)
    {
        SchedulerScriptData data(_scriptHandler, dt);
        ScriptEvent event(kScheduleEvent, &data);
        ScriptEngineManager::sendEventToLua(event);
    }
}

void TimerScriptHandler::cancel() {}

#endif

// implementation of Scheduler

// Priority level reserved for system services.
const int Scheduler::PRIORITY_SYSTEM = INT_MIN;

// Minimum priority level for user scheduling.
const int Scheduler::PRIORITY_NON_SYSTEM_MIN = PRIORITY_SYSTEM + 1;

Scheduler::Scheduler()
    : _timeScale(1.0f)
    , _indexMapLocked(false)
#if AX_ENABLE_SCRIPT_BINDING
    , _scriptHandlerEntries(20)
#endif
{}

Scheduler::~Scheduler()
{
    unscheduleAll();
    _timers.flushDeadSlots();
}

namespace
{
ssize_t findTimer(const TimerHandle& slot, const auto& matchFn, bool skipExhausted)
{
    for (size_t i = 0; i < slot.timers.size(); ++i)
    {
        auto timer = slot.timers[i].timer.get();
        if ((!skipExhausted || !timer->isExhausted()) && matchFn(timer))
            return static_cast<ssize_t>(i);
    }
    return -1;
}

auto matchTimer(std::string_view key)
{
    return [key](const Timer* timer) {
        auto callback = dynamic_cast<const TimerTargetCallback*>(timer);
        return callback && key == callback->getKey();
    };
}

auto matchTimer(SEL_SCHEDULE selector)
{
    return [selector](const Timer* timer) {
        auto entry = dynamic_cast<const TimerTargetSelector*>(timer);
        return entry && selector == entry->getSelector();
    };
}

auto matchTimer(const TimerTargetCallback& timer) { return matchTimer(timer.getKey()); }
auto matchTimer(const TimerTargetSelector& timer) { return matchTimer(timer.getSelector()); }
}  // namespace

void Scheduler::retireTimerSlot(uint32_t slotIdx)
{
    auto& slot = _timers[slotIdx];
    if (slot.target == nullptr)
        return;

    if (slot.currentTimer != nullptr && !slot.currentTimer->isAborted() &&
        findTimer(slot, [current = slot.currentTimer](const Timer* timer) { return timer == current; }, false) >= 0)
    {
        slot.currentTimer->retain();
        slot.currentTimer->setAborted();
    }

    auto timersToRelease = std::move(slot.timers);
    _timers.retire(slotIdx);

    // Release in registration order; std::vector destruction order is reverse on libc++.
    for (auto& entry : timersToRelease)
        entry.timer.reset();
}

void Scheduler::removeTimerAt(uint32_t slotIdx, ssize_t index)
{
    auto& slot   = _timers[slotIdx];
    Timer* timer = slot.timers[index].timer.get();
    if (timer == slot.currentTimer && !timer->isAborted())
    {
        timer->retain();  // stepTimerSlot releases it after the active callback returns.
        timer->setAborted();
    }

    if (slot.timerIndex >= index)
        --slot.timerIndex;

    // Move out before vector::erase() so a Timer/lambda destructor cannot run while entries are shifting.
    RefPtr<Timer> removed = std::move(slot.timers[index].timer);
    slot.timers.erase(slot.timers.begin() + index);
    if (slot.timers.empty())
        retireTimerSlot(slotIdx);
}

template <class MatchFn, class CreateFn>
void Scheduler::scheduleTimer(void* target,
                              float interval,
                              unsigned int repeat,
                              float delay,
                              bool paused,
                              const MatchFn& matchFn,
                              const CreateFn& createFn)
{
    AXASSERT(target, "Argument target must be non-nullptr");

    auto resetExisting = [&](uint32_t slotIdx, const auto& predFn) {
        auto& slot = _timers[slotIdx];
        AXASSERT(slot.paused == paused, "Timer target already has a different pause state");
        auto index = findTimer(slot, predFn, true);
        if (index < 0)
            return false;

        AXLOGD("Scheduler#schedule. Reiniting timer with interval {:.4f}, repeat {}, delay {:.4f}", interval, repeat,
               delay);
        auto& entry = slot.timers[index];
        entry.timer->setupTimerWithInterval(interval, repeat, delay);
        // A reset, including a self-reset, gets the same initialization tick as a new timer.
        entry.wave = _timers.nextWave();
        _timers.queueForNextWave(slotIdx);
        return true;
    };

    auto idx = _timers.find(target);
    if (idx != kInvalidIndex && resetExisting(idx, matchFn))
        return;

    // Copying the callback can retire the target, grow the pool, or register the same key.
    const auto epoch = ++_timerScheduleEpoch;
    auto timer       = createFn();
    if (_timerScheduleEpoch != epoch)
    {
        idx = _timers.find(target);
        if (idx != kInvalidIndex && resetExisting(idx, matchTimer(*timer)))
            return;
    }
    else if (idx != kInvalidIndex && _timers[idx].target != target)
    {
        // Pool storage never shrinks; target mismatch means the slot was retired without a nested schedule.
        idx = kInvalidIndex;
    }

    if (idx == kInvalidIndex)
        idx = _timers.allocate(target, paused);

    auto& slot = _timers[idx];
    AXASSERT(slot.paused == paused, "Timer target already has a different pause state");
    if (slot.timers.empty())
        slot.timers.reserve(10);
    slot.timers.push_back({std::move(timer), _timers.nextWave()});
    _timers.queueForNextWave(idx);
}

template <class MatchFn>
void Scheduler::unscheduleTimer(const void* target, const MatchFn& matchFn)
{
    if (auto slotIdx = _timers.find(target); slotIdx != kInvalidIndex)
    {
        // A timer can cancel itself after its last callback, when it is already exhausted.
        if (auto index = findTimer(_timers[slotIdx], matchFn, false); index >= 0)
            removeTimerAt(slotIdx, index);
    }
}

template <class MatchFn>
bool Scheduler::isTimerScheduled(const void* target, const MatchFn& matchFn) const
{
    const auto slotIdx = _timers.find(target);
    return slotIdx != kInvalidIndex && findTimer(_timers[slotIdx], matchFn, true) >= 0;
}

void Scheduler::schedule(const SchedulerFunc& callback, void* target, float interval, bool paused, std::string_view key)
{
    this->schedule(callback, target, interval, AX_REPEAT_FOREVER, 0.0f, paused, key);
}

void Scheduler::schedule(const SchedulerFunc& callback,
                         void* target,
                         float interval,
                         unsigned int repeat,
                         float delay,
                         bool paused,
                         std::string_view key)
{
    AXASSERT(!key.empty(), "key should not be empty!");
    scheduleTimer(target, interval, repeat, delay, paused, matchTimer(key), [&] {
        RefPtr<TimerTargetCallback> timer(new TimerTargetCallback(), tlx::adopt_object);
        timer->initWithCallback(this, callback, target, key, interval, repeat, delay);
        return timer;
    });
}

void Scheduler::unschedule(std::string_view key, void* target)
{
    if (target != nullptr && !key.empty())
        unscheduleTimer(target, matchTimer(key));
}

void Scheduler::priorityIn(tlx::pod_vector<SchedHandle*>& list,
                           const SchedulerFunc& callback,
                           void* target,
                           int priority,
                           bool paused)
{
    auto sched = new SchedHandle(&list, callback, target, priority, paused);
    tlx::ordered_insert(list, sched,
                        [](const SchedHandle* lhs, const SchedHandle* rhs) { return lhs->priority < rhs->priority; });

    _schedIndexMap.emplace(target, sched);
}

void Scheduler::appendIn(tlx::pod_vector<SchedHandle*>& list, const SchedulerFunc& callback, void* target, bool paused)
{
    auto sched = new SchedHandle(&list, callback, target, 0, paused);
    list.emplace_back(sched);
    _schedIndexMap.emplace(target, sched);
}

void Scheduler::addToWaitList(const SchedulerFunc& callback, void* target, int priority, bool paused)
{
    auto sched = new SchedHandle(&_waitList, callback, target, priority, paused);
    _waitList.emplace_back(sched);
    _schedIndexMap.emplace(target, sched);
}

void Scheduler::activeWaitList()
{
    for (auto sched : _waitList)
    {
        if (sched->priority == 0)
        {
            sched->owner = &_updates0List;
            _updates0List.emplace_back(sched);
        }
        else if (sched->priority > 0)
        {
            sched->owner = &_updatesPosList;
            tlx::ordered_insert(_updatesPosList, sched, [](const SchedHandle* lhs, const SchedHandle* rhs) {
                return lhs->priority < rhs->priority;
            });
        }
        else
        {
            sched->owner = &_updatesNegList;
            tlx::ordered_insert(_updatesNegList, sched, [](const SchedHandle* lhs, const SchedHandle* rhs) {
                return lhs->priority < rhs->priority;
            });
        }
    }
    _waitList.clear();
}

void Scheduler::schedulePerFrame(const SchedulerFunc& callback, void* target, int priority, bool paused)
{
    auto updateIt = _schedIndexMap.find(target);
    if (updateIt != _schedIndexMap.end())
    {
        // change priority: should unschedule it first
        if (updateIt->second->priority != priority)
        {
            unscheduleUpdate(target);
        }
        else
        {
            // don't add it again
            return;
        }
    }

    if (!_indexMapLocked)
    {
        // most of the updates are going to be 0, that's way there
        // is an special list for updates with priority 0
        if (priority == 0)
        {
            appendIn(_updates0List, callback, target, paused);
        }
        else if (priority < 0)
        {
            priorityIn(_updatesNegList, callback, target, priority, paused);
        }
        else
        {
            // priority > 0
            priorityIn(_updatesPosList, callback, target, priority, paused);
        }
    }
    else
    {
        addToWaitList(callback, target, priority, paused);
    }
}

bool Scheduler::isScheduled(std::string_view key, const void* target) const
{
    AXASSERT(!key.empty(), "Argument key must not be empty");
    AXASSERT(target, "Argument target must be non-nullptr");

    return isTimerScheduled(target, matchTimer(key));
}

void Scheduler::unscheduleUpdate(void* target)
{
    if (target == nullptr)
    {
        return;
    }

    auto updateIt = _schedIndexMap.find(target);
    if (updateIt != _schedIndexMap.end())
    {
        auto sched = updateIt->second;
        // Destroying the callback may schedule another update for the same target.
        _schedIndexMap.erase(updateIt);

        if (!_indexMapLocked)
        {
            tlx::erase(*sched->owner, sched);
            delete sched;
        }
        else
        {
            sched->markedForDeletion = true;
            _updateDeleteVector.emplace_back(sched);
        }
    }
}

void Scheduler::unscheduleAll()
{
    unscheduleAllWithMinPriority(PRIORITY_SYSTEM);
}

void Scheduler::unscheduleAllWithMinPriority(int minPriority)
{
    // Custom Selectors
    _timers.removeAll([this](uint32_t slotIdx) {
        void* const target = _timers[slotIdx].target;
        retireTimerSlot(slotIdx);
        unscheduleUpdate(target);
    });

    tlx::pod_vector<void*> targets;

    for (auto&& entry : _waitList)
    {
        targets.push_back(entry->target);
    }

    // Updates selectors
    if (minPriority < 0)
    {
        for (auto&& entry : _updatesNegList)
        {
            if (entry->priority >= minPriority)
            {
                targets.push_back(entry->target);
            }
        }
    }

    if (minPriority <= 0)
    {
        for (auto&& entry : _updates0List)
        {
            targets.push_back(entry->target);
        }
    }

    for (auto&& entry : _updatesPosList)
    {
        if (entry->priority >= minPriority)
        {
            targets.push_back(entry->target);
        }
    }

    for (auto target : targets)
        unscheduleUpdate(target);

#if AX_ENABLE_SCRIPT_BINDING
    _scriptHandlerEntries.clear();
#endif
}

void Scheduler::unscheduleAllForTarget(void* target)
{
    // explicit nullptr handling
    if (target == nullptr)
        return;

    // Custom Selectors
    if (auto slotIdx = _timers.find(target); slotIdx != kInvalidIndex)
        retireTimerSlot(slotIdx);
    unscheduleUpdate(target);
}

#if AX_ENABLE_SCRIPT_BINDING
unsigned int Scheduler::scheduleScriptFunc(unsigned int handler, float interval, bool paused)
{
    SchedulerScriptHandlerEntry* entry = SchedulerScriptHandlerEntry::create(handler, interval, paused);
    _scriptHandlerEntries.pushBack(entry);
    return entry->getEntryId();
}

unsigned int Scheduler::scheduleScriptFunc(const SchedulerFunc& callback, float interval, bool paused)
{
    SchedulerScriptHandlerEntry* entry = SchedulerScriptHandlerEntry::create(callback, interval, paused);
    _scriptHandlerEntries.pushBack(entry);
    return entry->getEntryId();
}

void Scheduler::unscheduleScriptEntry(unsigned int scheduleScriptEntryID)
{
    for (ssize_t i = _scriptHandlerEntries.size() - 1; i >= 0; i--)
    {
        SchedulerScriptHandlerEntry* entry = _scriptHandlerEntries.at(i);
        if (entry->getEntryId() == (int)scheduleScriptEntryID)
        {
            entry->markedForDeletion();
            break;
        }
    }
}

#endif

void Scheduler::resumeTarget(void* target)
{
    AXASSERT(target != nullptr, "target can't be nullptr!");

    // custom selectors
    if (auto slotIdx = _timers.find(target); slotIdx != kInvalidIndex)
        _timers[slotIdx].paused = false;

    // update selector
    auto updateIt = _schedIndexMap.find(target);
    if (updateIt != _schedIndexMap.end())
    {
        updateIt->second->paused = false;
    }
}

void Scheduler::pauseTarget(void* target)
{
    AXASSERT(target != nullptr, "target can't be nullptr!");

    // custom selectors
    if (auto slotIdx = _timers.find(target); slotIdx != kInvalidIndex)
        _timers[slotIdx].paused = true;

    // update selector
    auto updateIt = _schedIndexMap.find(target);
    if (updateIt != _schedIndexMap.end())
    {
        updateIt->second->paused = true;
    }
}

bool Scheduler::isTargetPaused(void* target)
{
    AXASSERT(target != nullptr, "target must be non nil");

    // Custom selectors
    if (auto slotIdx = _timers.find(target); slotIdx != kInvalidIndex)
        return _timers[slotIdx].paused;

    // We should check update selectors if target does not have custom selectors
    auto updateIt = _schedIndexMap.find(target);
    if (updateIt != _schedIndexMap.end())
    {
        return updateIt->second->paused;
    }

    return false;  // should never get here
}

std::set<void*> Scheduler::pauseAllTargets()
{
    return pauseAllTargetsWithMinPriority(PRIORITY_SYSTEM);
}

std::set<void*> Scheduler::pauseAllTargetsWithMinPriority(int minPriority)
{
    std::set<void*> idsWithSelectors;

    // Custom Selectors
    _timers.forEachLive([&idsWithSelectors](TimerHandle& timerHandle) {
        timerHandle.paused = true;
        idsWithSelectors.insert(timerHandle.target);
    });

    // Updates selectors
    if (minPriority < 0)
    {
        for (auto&& entry : _updatesNegList)
        {
            if (entry->priority >= minPriority)
            {
                entry->paused = true;
                idsWithSelectors.insert(entry->target);
            }
        }
    }

    if (minPriority <= 0)
    {
        for (auto&& entry : _updates0List)
        {
            entry->paused = true;
            idsWithSelectors.insert(entry->target);
        }
    }

    for (auto&& entry : _updatesPosList)
    {
        if (entry->priority >= minPriority)
        {
            entry->paused = true;
            idsWithSelectors.insert(entry->target);
        }
    }

    return idsWithSelectors;
}

void Scheduler::resumeTargets(const std::set<void*>& targetsToResume)
{
    for (const auto& obj : targetsToResume)
    {
        this->resumeTarget(obj);
    }
}

// main loop
void Scheduler::update(float dt)
{
    AX_PROFILER_ZONE_SCOPED;

    // active waitlist
    if (!_waitList.empty())
        activeWaitList();

    _indexMapLocked = true;

    if (_timeScale != 1.0f)
    {
        dt *= _timeScale;
    }

    //
    // Selector callbacks
    //

    // Iterate over all the Updates' selectors
    // updates with priority < 0
    for (auto&& entry : _updatesNegList)
    {
        if ((!entry->paused) && (!entry->markedForDeletion))
        {
            entry->callback(dt);
        }
    }

    // updates with priority == 0
    for (auto&& entry : _updates0List)
    {
        if ((!entry->paused) && (!entry->markedForDeletion))
        {
            entry->callback(dt);
        }
    }

    // updates with priority > 0
    for (auto&& entry : _updatesPosList)
    {
        if ((!entry->paused) && (!entry->markedForDeletion))
        {
            entry->callback(dt);
        }
    }

    // Iterate over all the custom selectors
    const bool hitWaveLimit = _timers.runWaves(
        [](TimerHandle& slot) {
            for (auto& entry : slot.timers)
                entry.wave = 0;
        },
        [this, dt](uint32_t slotIdx, uint32_t execWave, bool exactWave) {
            stepTimerSlot(slotIdx, dt, execWave, exactWave);
        });

    if (hitWaveLimit)
    {
        AXLOGW(
            "Scheduler::update reached max same-frame wave limit ({}); remaining newly scheduled timers "
            "will initialize on the next frame.",
            TimerPool::kMaxSameFrameWaves);
    }

    // Destructors can append to this queue. Re-read its size and copy each pointer before deleting it.
    for (size_t i = 0; i < _updateDeleteVector.size(); ++i)
    {
        auto sched = _updateDeleteVector[i];
        tlx::erase(*sched->owner, sched);
        delete sched;
    }
    _updateDeleteVector.clear();

    _indexMapLocked = false;

#if AX_ENABLE_SCRIPT_BINDING
    //
    // Script callbacks
    //

    // Iterate over all the script callbacks
    if (!_scriptHandlerEntries.empty())
    {
        for (auto i = _scriptHandlerEntries.size() - 1; i >= 0; i--)
        {
            SchedulerScriptHandlerEntry* eachEntry = _scriptHandlerEntries.at(i);
            if (eachEntry->isMarkedForDeletion())
            {
                _scriptHandlerEntries.erase(i);
            }
            else if (!eachEntry->isPaused())
            {
                eachEntry->getTimer()->update(dt);
            }
        }
    }
#endif
}

void Scheduler::stepTimerSlot(uint32_t slotIdx, float dt, uint32_t execWave, bool exactWave)
{
    // The 'timers' array and pool may change while inside this loop, so always re-index via slotIdx.
    for (_timers[slotIdx].timerIndex = 0;
         _timers[slotIdx].target != nullptr && !_timers[slotIdx].paused &&
         _timers[slotIdx].timerIndex < static_cast<int>(_timers[slotIdx].timers.size());
         ++_timers[slotIdx].timerIndex)
    {
        auto& slot        = _timers[slotIdx];
        const auto& entry = slot.timers[slot.timerIndex];
        if (exactWave ? (entry.wave != execWave) : (entry.wave > execWave))
            continue;

        Timer* timer = entry.timer.get();
        AXASSERT(!timer->isAborted(), "An aborted timer should not be updated");

        slot.currentTimer = timer;
        timer->update(dt);

        if (timer->isAborted())
        {
            // The currentTimer told to remove itself. To prevent the timer from
            // accidentally deallocating itself before finishing its step, we retained
            // it. Now that step is done, it's safe to release it.
            timer->release();
        }

        _timers[slotIdx].currentTimer = nullptr;
    }
}

void Scheduler::schedule(SEL_SCHEDULE selector,
                         Object* target,
                         float interval,
                         unsigned int repeat,
                         float delay,
                         bool paused)
{
    scheduleTimer(target, interval, repeat, delay, paused, matchTimer(selector), [&] {
        RefPtr<TimerTargetSelector> timer(new TimerTargetSelector(), tlx::adopt_object);
        timer->initWithSelector(this, selector, target, interval, repeat, delay);
        return timer;
    });
}

void Scheduler::schedule(SEL_SCHEDULE selector, Object* target, float interval, bool paused)
{
    this->schedule(selector, target, interval, AX_REPEAT_FOREVER, 0.0f, paused);
}

bool Scheduler::isScheduled(SEL_SCHEDULE selector, const Object* target) const
{
    AXASSERT(selector, "Argument selector must be non-nullptr");
    AXASSERT(target, "Argument target must be non-nullptr");

    return isTimerScheduled(target, matchTimer(selector));
}

void Scheduler::unschedule(SEL_SCHEDULE selector, Object* target)
{
    if (target != nullptr && selector != nullptr)
        unscheduleTimer(target, matchTimer(selector));
}

}  // namespace ax
