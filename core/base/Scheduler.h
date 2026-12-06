/****************************************************************************
Copyright (c) 2008-2010 Ricardo Quesada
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

#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>
#include "base/axstd.h"
#include "base/Object.h"
#include "base/Vector.h"
#include "tsl/robin_map.h"

namespace ax
{

class Scheduler;

typedef std::function<void(float)> ccSchedulerFunc;

/**
 * @cond
 */
class AX_DLL Timer : public Object
{
protected:
    Timer();

public:
    void setupTimerWithInterval(float seconds, unsigned int repeat, float delay);
    void setAborted() { _aborted = true; }
    bool isAborted() const { return _aborted; }
    bool isExhausted() const;

    virtual void trigger(float dt) = 0;
    virtual void cancel()          = 0;

    /** triggers the timer */
    void update(float dt);

protected:
    Scheduler* _scheduler;  // weak ref
    float _elapsed;
    bool _runForever;
    bool _useDelay;
    unsigned int _timesExecuted;
    unsigned int _repeat;  // 0 = once, 1 is 2 x executed
    float _delay;
    float _interval;
    bool _aborted;
};

class AX_DLL TimerTargetSelector : public Timer
{
public:
    TimerTargetSelector();

    /** Initializes a timer with a target, a selector and an interval in seconds, repeat in number of times to repeat,
     * delay in seconds. */
    bool initWithSelector(Scheduler* scheduler,
                          SEL_SCHEDULE selector,
                          Object* target,
                          float seconds,
                          unsigned int repeat,
                          float delay);

    SEL_SCHEDULE getSelector() const { return _selector; }

    virtual void trigger(float dt) override;
    virtual void cancel() override;

protected:
    Object* _target;
    SEL_SCHEDULE _selector;
};

class AX_DLL TimerTargetCallback : public Timer
{
public:
    TimerTargetCallback();

    // Initializes a timer with a target, a lambda and an interval in seconds, repeat in number of times to repeat,
    // delay in seconds.
    bool initWithCallback(Scheduler* scheduler,
                          const ccSchedulerFunc& callback,
                          void* target,
                          std::string_view key,
                          float seconds,
                          unsigned int repeat,
                          float delay);

    const ccSchedulerFunc& getCallback() const { return _callback; }
    std::string_view getKey() const { return _key; }

    virtual void trigger(float dt) override;
    virtual void cancel() override;

protected:
    void* _target;
    ccSchedulerFunc _callback;
    std::string _key;
};

#if AX_ENABLE_SCRIPT_BINDING

class AX_DLL TimerScriptHandler : public Timer
{
public:
    bool initWithScriptHandler(int handler, float seconds);
    int getScriptHandler() const { return _scriptHandler; }

    virtual void trigger(float dt) override;
    virtual void cancel() override;

private:
    int _scriptHandler;
};

#endif

/**
 * @endcond
 */

/**
 * @addtogroup base
 * @{
 */

// data structures

struct SchedHandle
{
    SchedHandle(axstd::pod_vector<SchedHandle*>* o, const ccSchedulerFunc& cb, void* t, int pri, bool psd) noexcept
        : owner(o), callback(cb), target(t), priority(pri), paused(psd)
    {}
    SchedHandle(const SchedHandle&) = delete;
    axstd::pod_vector<SchedHandle*>* owner;  // the owner sched list of this sched
    ccSchedulerFunc callback;
    void* target;
    int priority;
    bool paused;
    // selector will no longer be called and entry will be removed at end of the next tick
    bool markedForDeletion = false;
};

struct TimerHandle
{
    static constexpr uint32_t kInvalidIndex = ~0u;

    void* target = nullptr;
    Vector<Timer*> timers;
    axstd::pod_vector<uint32_t> timerWaves;
    Timer* currentTimer = nullptr;
    int timerIndex      = 0;
    uint32_t prev       = kInvalidIndex;
    uint32_t next       = kInvalidIndex;
    bool paused         = false;
    bool wavePending    = false;

    TimerHandle()                              = default;
    TimerHandle(const TimerHandle&)            = delete;
    TimerHandle& operator=(const TimerHandle&) = delete;

    TimerHandle(TimerHandle&& other) noexcept
        : target(other.target)
        , timers(std::move(other.timers))
        , timerWaves(std::move(other.timerWaves))
        , currentTimer(other.currentTimer)
        , timerIndex(other.timerIndex)
        , prev(other.prev)
        , next(other.next)
        , paused(other.paused)
        , wavePending(other.wavePending)
    {
        other.target       = nullptr;
        other.currentTimer = nullptr;
        other.timerIndex   = 0;
        other.prev         = kInvalidIndex;
        other.next         = kInvalidIndex;
        other.paused       = false;
        other.wavePending  = false;
    }

    TimerHandle& operator=(TimerHandle&& other) noexcept
    {
        if (this != &other)
        {
            target             = other.target;
            timers             = std::move(other.timers);
            timerWaves         = std::move(other.timerWaves);
            currentTimer       = other.currentTimer;
            timerIndex         = other.timerIndex;
            prev               = other.prev;
            next               = other.next;
            paused             = other.paused;
            wavePending        = other.wavePending;
            other.target       = nullptr;
            other.timerWaves.clear();
            other.currentTimer = nullptr;
            other.timerIndex   = 0;
            other.prev         = kInvalidIndex;
            other.next         = kInvalidIndex;
            other.paused       = false;
            other.wavePending  = false;
        }
        return *this;
    }
};

#if AX_ENABLE_SCRIPT_BINDING
class SchedulerScriptHandlerEntry;
#endif

/** @brief Scheduler is responsible for triggering the scheduled callbacks.
You should not use system timer for your game logic. Instead, use this class.

There are 2 different types of callbacks (selectors):

- update selector: the 'update' selector will be called every frame. You can customize the priority.
- custom selector: A custom selector will be called every frame, or with a custom interval of time

The 'custom selectors' should be avoided when possible. It is faster, and consumes less memory to use the 'update
selector'.

*/
class AX_DLL Scheduler : public Object
{
public:
    /** Priority level reserved for system services.
     * @lua NA
     */
    static const int PRIORITY_SYSTEM;

    /** Minimum priority level for user scheduling.
     * Priority level of user scheduling should bigger then this value.
     *
     * @lua NA
     */
    static const int PRIORITY_NON_SYSTEM_MIN;

    /**
     * Constructor
     *
     */
    Scheduler();

    /**
     * Destructor
     *
     * @lua NA
     */
    virtual ~Scheduler();

    /**
     * Gets the time scale of schedule callbacks.
     * @see Scheduler::setTimeScale()
     */
    float getTimeScale() { return _timeScale; }
    /** Modifies the time of all scheduled callbacks.
    You can use this property to create a 'slow motion' or 'fast forward' effect.
    Default is 1.0. To create a 'slow motion' effect, use values below 1.0.
    To create a 'fast forward' effect, use values higher than 1.0.
    @since v0.8
    @warning It will affect EVERY scheduled selector / action.
    */
    void setTimeScale(float timeScale) { _timeScale = timeScale; }

    /** 'update' the scheduler.
     * You should NEVER call this method, unless you know what you are doing.
     * @lua NA
     */
    void update(float dt);

    /////////////////////////////////////

    // schedule

    /** The scheduled method will be called every 'interval' seconds.
     If paused is true, then it won't be called until it is resumed.
     If 'interval' is 0, it will be called every frame, but if so, it's recommended to use 'scheduleUpdate' instead.
     If the 'callback' is already scheduled, then only the interval parameter will be updated without re-scheduling it
     again. repeat let the action be repeated repeat + 1 times, use AX_REPEAT_FOREVER to let the action run continuously
     delay is the amount of time the action will wait before it'll start.
     @param callback The callback function.
     @param target The target of the callback function.
     @param interval The interval to schedule the callback. If the value is 0, then the callback will be scheduled every
     frame.
     @param repeat repeat+1 times to schedule the callback.
     @param delay Schedule call back after `delay` seconds. If the value is not 0, the first schedule will happen after
     `delay` seconds. But it will only affect first schedule. After first schedule, the delay time is determined by
     `interval`.
     @param paused Whether or not to pause the schedule.
     @param key The key to identify the callback function, because there is not way to identify a std::function<>.
     @since v3.0
     */
    void schedule(const ccSchedulerFunc& callback,
                  void* target,
                  float interval,
                  unsigned int repeat,
                  float delay,
                  bool paused,
                  std::string_view key);

    /** The scheduled method will be called every 'interval' seconds for ever.
     @param callback The callback function.
     @param target The target of the callback function.
     @param interval The interval to schedule the callback. If the value is 0, then the callback will be scheduled every
     frame.
     @param paused Whether or not to pause the schedule.
     @param key The key to identify the callback function, because there is not way to identify a std::function<>.
     @since v3.0
     */
    void schedule(const ccSchedulerFunc& callback, void* target, float interval, bool paused, std::string_view key);

    /** The scheduled method will be called every `interval` seconds.
     If paused is true, then it won't be called until it is resumed.
     If 'interval' is 0, it will be called every frame, but if so, it's recommended to use 'scheduleUpdate' instead.
     If the selector is already scheduled, then only the interval parameter will be updated without re-scheduling it
     again. repeat let the action be repeated repeat + 1 times, use AX_REPEAT_FOREVER to let the action run continuously
     delay is the amount of time the action will wait before it'll start

     @param selector The callback function.
     @param target The target of the callback function.
     @param interval The interval to schedule the callback. If the value is 0, then the callback will be scheduled every
     frame.
     @param repeat repeat+1 times to schedule the callback.
     @param delay Schedule call back after `delay` seconds. If the value is not 0, the first schedule will happen after
     `delay` seconds. But it will only affect first schedule. After first schedule, the delay time is determined by
     `interval`.
     @param paused Whether or not to pause the schedule.
     @since v3.0
     */
    void schedule(SEL_SCHEDULE selector, Object* target, float interval, unsigned int repeat, float delay, bool paused);

    /** The scheduled method will be called every `interval` seconds for ever.
     @param selector The callback function.
     @param target The target of the callback function.
     @param interval The interval to schedule the callback. If the value is 0, then the callback will be scheduled every
     frame.
     @param paused Whether or not to pause the schedule.
     */
    void schedule(SEL_SCHEDULE selector, Object* target, float interval, bool paused);

    /** Schedules the 'update' selector for a given target with a given priority.
     The 'update' selector will be called every frame.
     The lower the priority, the earlier it is called.
     @since v3.0
     @lua NA
     */
    template <class T>
    void scheduleUpdate(T* target, int priority, bool paused)
    {
        this->schedulePerFrame([target](float dt) { target->update(dt); }, target, priority, paused);
    }

#if AX_ENABLE_SCRIPT_BINDING
    // Schedule for script bindings.
    /** The scheduled script callback will be called every 'interval' seconds.
     If paused is true, then it won't be called until it is resumed.
     If 'interval' is 0, it will be called every frame.
     return schedule script entry ID, used for unscheduleScriptFunc().

     @warn Don't invoke this function unless you know what you are doing.
     @lua NA
     */
    unsigned int scheduleScriptFunc(unsigned int handler, float interval, bool paused);
#endif
    /////////////////////////////////////

    // unschedule

    /** Unschedules a callback for a key and a given target.
     If you want to unschedule the 'callbackPerFrame', use unscheduleUpdate.
     @param key The key to identify the callback function, because there is not way to identify a std::function<>.
     @param target The target to be unscheduled.
     @since v3.0
     */
    void unschedule(std::string_view key, void* target);

    /** Unschedules a selector for a given target.
     If you want to unschedule the "update", use `unscheduleUpdate()`.
     @param selector The selector that is unscheduled.
     @param target The target of the unscheduled selector.
     @since v3.0
     */
    void unschedule(SEL_SCHEDULE selector, Object* target);

    /** Unschedules the update selector for a given target
     @param target The target to be unscheduled.
     @since v0.99.3
     */
    void unscheduleUpdate(void* target);

    /** Unschedules all selectors for a given target.
     This also includes the "update" selector.
     @param target The target to be unscheduled.
     @since v0.99.3
     @lua NA
     */
    void unscheduleAllForTarget(void* target);

    /** Unschedules all selectors from all targets.
     You should NEVER call this method, unless you know what you are doing.
     @since v0.99.3
     */
    void unscheduleAll();

    /** Unschedules all selectors from all targets with a minimum priority.
     You should only call this with `PRIORITY_NON_SYSTEM_MIN` or higher.
     @param minPriority The minimum priority of selector to be unscheduled. Which means, all selectors which
            priority is higher than minPriority will be unscheduled.
     @since v2.0.0
     */
    void unscheduleAllWithMinPriority(int minPriority);

#if AX_ENABLE_SCRIPT_BINDING
    /** Unschedule a script entry.
     * @warning Don't invoke this function unless you know what you are doing.
     * @lua NA
     */
    void unscheduleScriptEntry(unsigned int scheduleScriptEntryID);
#endif

    /////////////////////////////////////

    // isScheduled

    /** Checks whether a callback associated with 'key' and 'target' is scheduled.
     @param key The key to identify the callback function, because there is not way to identify a std::function<>.
     @param target The target of the callback.
     @return True if the specified callback is invoked, false if not.
     @since v3.0.0
     */
    bool isScheduled(std::string_view key, const void* target) const;

    /** Checks whether a selector for a given target is scheduled.
     @param selector The selector to be checked.
     @param target The target of the callback.
     @return True if the specified selector is invoked, false if not.
     @since v3.0
     */
    bool isScheduled(SEL_SCHEDULE selector, const Object* target) const;

    /////////////////////////////////////

    /** Pauses the target.
     All scheduled selectors/update for a given target won't be 'ticked' until the target is resumed.
     If the target is not present, nothing happens.
     @param target The target to be paused.
     @since v0.99.3
     */
    void pauseTarget(void* target);

    /** Resumes the target.
     The 'target' will be unpaused, so all schedule selectors/update will be 'ticked' again.
     If the target is not present, nothing happens.
     @param target The target to be resumed.
     @since v0.99.3
     */
    void resumeTarget(void* target);

    /** Returns whether or not the target is paused.
     * @param target The target to be checked.
     * @return True if the target is paused, false if not.
     * @since v1.0.0
     * @lua NA
     */
    bool isTargetPaused(void* target);

    /** Pause all selectors from all targets.
      You should NEVER call this method, unless you know what you are doing.
     @since v2.0.0
      */
    std::set<void*> pauseAllTargets();

    /** Pause all selectors from all targets with a minimum priority.
      You should only call this with PRIORITY_NON_SYSTEM_MIN or higher.
      @param minPriority The minimum priority of selector to be paused. Which means, all selectors which
            priority is higher than minPriority will be paused.
      @since v2.0.0
      */
    std::set<void*> pauseAllTargetsWithMinPriority(int minPriority);

    /** Resume selectors on a set of targets.
     This can be useful for undoing a call to pauseAllSelectors.
     @param targetsToResume The set of targets to be resumed.
     @since v2.0.0
      */
    void resumeTargets(const std::set<void*>& targetsToResume);

    /** Calls a function on the axmol thread. Useful when you need to call a axmol function from another thread.
     This function is thread safe.
     @param function The function to be run in axmol thread.
     @since axmol
     */
    void runOnAxmolThread(std::function<void()> action);
#ifndef AX_CORE_PROFILE
    AX_DEPRECATED(2.1) void performFunctionInCocosThread(std::function<void()> action)
    {
        runOnAxmolThread(std::move(action));
    }
#endif
    /**
     * Remove all pending functions queued to be performed with Scheduler::runOnAxmolThread
     * Functions unscheduled in this manner will not be executed
     * This function is thread safe
     * @since v3.14
     */
    void removeAllPendingActions();
#ifndef AX_CORE_PROFILE
    AX_DEPRECATED(2.1) void removeAllFunctionsToBePerformedInCocosThread() { removeAllPendingActions(); }
#endif
protected:
    /** Schedules the 'callback' function for a given target with a given priority.
     The 'callback' selector will be called every frame.
     The lower the priority, the earlier it is called.
     @note This method is only for internal use.
     @since v3.0
     */
    void schedulePerFrame(const ccSchedulerFunc& callback, void* target, int priority, bool paused);

    // update specific

    void priorityIn(axstd::pod_vector<SchedHandle*>& list,
                    const ccSchedulerFunc& callback,
                    void* target,
                    int priority,
                    bool paused);
    void appendIn(axstd::pod_vector<SchedHandle*>& list, const ccSchedulerFunc& callback, void* target, bool paused);

    void addToWaitList(const ccSchedulerFunc& callback, void* target, int priority, bool paused);

    void activeWaitList();

    static constexpr uint32_t kInvalidIndex      = TimerHandle::kInvalidIndex;
    static constexpr uint32_t kMaxSameFrameWaves = 8;

    uint32_t allocateTimerSlot(void* target, bool paused);
    void unlinkAndFreeTimerSlot(uint32_t slotIdx);
    void retireTimerSlot(uint32_t slotIdx);
    void unscheduleAllForSlot(uint32_t slotIdx);
    void stepTimerSlot(uint32_t slotIdx, float dt, uint32_t execWave, bool exactWave);
    void flushDeadTimerSlots();

    float _timeScale;

    axstd::pod_vector<SchedHandle*> _waitList; // list wait active

    //
    // "updates with priority" stuff
    //
    axstd::pod_vector<SchedHandle*> _updatesNegList;  // list of priority < 0
    axstd::pod_vector<SchedHandle*> _updates0List;    // list priority == 0
    axstd::pod_vector<SchedHandle*> _updatesPosList;  // list priority > 0
    // weak reference SchedHandle map used to fetch quickly the list entries for pause,delete,etc
    std::unordered_map<void*, SchedHandle*> _schedIndexMap;

    // the vector holds list entries that needs to be deleted after update
    axstd::pod_vector<SchedHandle*> _updateDeleteVector;

    // Used for "selectors with interval"
    std::vector<TimerHandle> _timerPool;
    tsl::robin_map<const void*, uint32_t> _timerTargetMap;
    axstd::pod_vector<uint32_t> _pendingTimerSlots;
    axstd::pod_vector<uint32_t> _deadTimerSlots;
    uint32_t _timerHead        = kInvalidIndex;
    uint32_t _timerTail        = kInvalidIndex;
    uint32_t _timerFreeHead    = kInvalidIndex;
    uint32_t _nextTimerWave    = 1;
    uint32_t _timerUpdateDepth = 0;
    // If true unschedule will not remove anything from a hash. Elements will only be marked for deletion.
    bool _indexMapLocked;

#if AX_ENABLE_SCRIPT_BINDING
    Vector<SchedulerScriptHandlerEntry*> _scriptHandlerEntries;
#endif

    // Used for "perform action"
    std::vector<std::function<void()>> _actionsToPerform;
    std::mutex _performMutex;
};

// end of base group
/** @} */

}
