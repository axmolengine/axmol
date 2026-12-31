/****************************************************************************
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#pragma once

/// @cond DO_NOT_SHOW

#include <stdint.h>
#include <vector>
#include "axmol/tlx/hlookup.hpp"
#include "axmol/tlx/vector.hpp"

namespace ax
{

// Internal indexed slot pool with FIFO intrusive links, tombstone retirement,
// and same-frame bounded wave iteration shared by ActionManager and Scheduler.
// Callers retain ownership of target/entry lifetimes and execution semantics.
template <typename Target, typename Slot>
class TargetWavePool
{
public:
    static constexpr uint32_t kInvalidIndex = ~0u;
    // Limit extra batches so callbacks cannot keep the current frame running indefinitely.
    static constexpr uint32_t kMaxSameFrameWaves = 8;

    static_assert(Slot::kInvalidIndex == kInvalidIndex, "Slot::kInvalidIndex must match TargetWavePool::kInvalidIndex");

    Slot& operator[](uint32_t slotIdx) noexcept { return _pool[slotIdx]; }
    const Slot& operator[](uint32_t slotIdx) const noexcept { return _pool[slotIdx]; }

    uint32_t nextWave() const noexcept { return _nextWave; }
    bool isUpdating() const noexcept { return _updateDepth > 0; }

    uint32_t find(const Target* target) const
    {
        auto it = _targetMap.find(target);
        return it != _targetMap.end() ? it->second : kInvalidIndex;
    }

    uint32_t allocate(Target* target, bool paused)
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

        auto& slot  = _pool[slotIdx];
        slot.target = target;
        slot.paused = paused;
        slot.prev   = _tail;
        slot.next   = kInvalidIndex;

        if (_tail != kInvalidIndex)
            _pool[_tail].next = slotIdx;
        else
            _head = slotIdx;
        _tail = slotIdx;

        _targetMap.emplace(target, slotIdx);
        return slotIdx;
    }

    void queueForNextWave(uint32_t slotIdx)
    {
        auto& slot = _pool[slotIdx];
        if (_updateDepth > 0 && !slot.wavePending)
        {
            slot.wavePending = true;
            _pendingSlots.push_back(slotIdx);
        }
    }

    // Callers should move out owned entry containers before calling retire() so entry
    // destructors cannot observe a half-retired slot.
    Target* retire(uint32_t slotIdx)
    {
        auto& slot     = _pool[slotIdx];
        Target* target = slot.target;
        if (target == nullptr)
            return nullptr;

        _targetMap.erase(target);
        slot.target      = nullptr;
        slot.wavePending = false;

        if (_updateDepth > 0)
            _deadSlots.push_back(slotIdx);
        else
            unlinkAndFree(slotIdx);

        return target;
    }

    void flushDeadSlots()
    {
        if (_deadSlots.empty())
            return;

        for (uint32_t slotIdx : _deadSlots)
            unlinkAndFree(slotIdx);
        _deadSlots.clear();
    }

    template <class Fn>
    void forEachLive(const Fn& fn)
    {
        for (uint32_t idx = _head; idx != kInvalidIndex; idx = _pool[idx].next)
        {
            if (_pool[idx].target != nullptr)
                fn(_pool[idx]);
        }
    }

    template <class Fn>
    void forEachLive(const Fn& fn) const
    {
        for (uint32_t idx = _head; idx != kInvalidIndex; idx = _pool[idx].next)
        {
            if (_pool[idx].target != nullptr)
                fn(_pool[idx]);
        }
    }

    template <class Fn>
    void removeAll(const Fn& fn)
    {
        if (_updateDepth == 0)
        {
            while (_head != kInvalidIndex)
                fn(_head);
        }
        else
        {
            for (uint32_t idx = _head; idx != kInvalidIndex; idx = _pool[idx].next)
            {
                if (_pool[idx].target != nullptr)
                    fn(idx);
            }
        }
    }

    // Returns true if the same-frame wave cap was hit with newly queued slots remaining.
    template <class ResetWavesFn, class StepSlotFn>
    bool runWaves(const ResetWavesFn& resetWavesFn, const StepSlotFn& stepSlotFn)
    {
        if (_updateDepth == 0 && _nextWave >= 0xFFFFFF00u)
        {
            for (auto& slot : _pool)
                resetWavesFn(slot);
            _nextWave = 1;
        }

        ++_updateDepth;

        // Wave 0: step entries registered before this update().
        const uint32_t wave0     = _nextWave++;
        const uint32_t wave0Tail = _tail;
        for (uint32_t idx = _head; idx != kInvalidIndex;)
        {
            const bool atWave0Tail = (idx == wave0Tail);
            if (_pool[idx].target != nullptr)
                stepSlotFn(idx, wave0, false);
            if (atWave0Tail)
                break;
            idx = _pool[idx].next;
        }

        // Wave 1..K: drain entries queued during update() within the same frame so batches
        // synchronize regardless of target traversal order.
        uint32_t extraWaves = 0;
        while (!_pendingSlots.empty() && extraWaves < kMaxSameFrameWaves)
        {
            ++extraWaves;
            tlx::pod_vector<uint32_t> waveTargets;
            waveTargets.swap(_pendingSlots);

            for (uint32_t idx : waveTargets)
                _pool[idx].wavePending = false;

            const uint32_t execWave = _nextWave++;
            for (uint32_t idx : waveTargets)
            {
                if (_pool[idx].target != nullptr)
                    stepSlotFn(idx, execWave, true);
            }
        }

        const bool hitWaveLimit = !_pendingSlots.empty();
        if (hitWaveLimit)
        {
            for (uint32_t idx : _pendingSlots)
                _pool[idx].wavePending = false;
            _pendingSlots.clear();
        }

        if (--_updateDepth == 0)
            flushDeadSlots();

        return hitWaveLimit;
    }

private:
    void unlinkAndFree(uint32_t slotIdx)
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

        slot      = {};
        slot.next = _freeHead;
        _freeHead = slotIdx;
    }

    std::vector<Slot> _pool;
    tlx::hash_map<const Target*, uint32_t> _targetMap;
    tlx::pod_vector<uint32_t> _pendingSlots;
    tlx::pod_vector<uint32_t> _deadSlots;
    uint32_t _head        = kInvalidIndex;
    uint32_t _tail        = kInvalidIndex;
    uint32_t _freeHead    = kInvalidIndex;
    uint32_t _nextWave    = 1;  // Batch ID assigned to newly queued entries.
    uint32_t _updateDepth = 0;
};

}  // namespace ax

/// @endcond
