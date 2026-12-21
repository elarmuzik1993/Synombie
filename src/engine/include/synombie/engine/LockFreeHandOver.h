// SPDX-License-Identifier: GPL-3.0-or-later
// From Model 51 X (src/engine/include/model51x/engine/LockFreeHandOver.h); see NOTICE.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>

namespace synombie::engine
{

/** Hands owned structures from one producer thread (the message thread) to one consumer (the audio
    thread) and back (AUDIO-THREAD.md R21). Objects travel forward owned, are used on the audio thread
    through raw pointers, and travel back to be freed by the producer: the audio thread never frees
    one. Fixed capacity; nothing allocates after construction.

    Two single-producer, single-consumer rings of `Capacity` pointers, with acquire/release counters.
    When the way back is full, the consumer parks items in its own fixed array and passes them on as
    room appears. Those two hold 2 * `Capacity`, and publish() refuses while that many objects are
    out (published and not yet freed), so there is always room and nothing is dropped. (Changed from
    Model 51 X, which had no such limit and could lose an object.) Destroying it, once neither thread
    uses it, frees everything still inside. */
template<typename T, std::size_t Capacity = 8>
class LockFreeHandOver
{
public:
    LockFreeHandOver() = default;
    LockFreeHandOver (const LockFreeHandOver&) = delete;
    LockFreeHandOver& operator= (const LockFreeHandOver&) = delete;

    ~LockFreeHandOver()
    {
        for (auto i = forwardRead.load(); i != forwardWrite.load(); ++i)
            delete forward[i % Capacity];
        for (auto i = backRead.load(); i != backWrite.load(); ++i)
            delete back[i % Capacity];
        for (auto* item : parked)
            delete item;
    }

    /** Producer. On success takes `item` (it becomes null); when the ring is full, or too many
        objects wait to be freed (freeRetired()), leaves it. */
    bool publish (std::unique_ptr<T>& item) noexcept
    {
        const auto w = forwardWrite.load (std::memory_order_relaxed);
        if (out == 2 * Capacity || w - forwardRead.load (std::memory_order_acquire) == Capacity)
            return false;

        forward[w % Capacity] = item.release();
        forwardWrite.store (w + 1, std::memory_order_release);
        ++out;
        return true;
    }

    /** Consumer. The newest published object, or nullptr when nothing is new; any older ones not yet
        taken go straight back to the producer. */
    T* takeNewest() noexcept
    {
        flushParked();

        const auto r = forwardRead.load (std::memory_order_relaxed);
        const auto w = forwardWrite.load (std::memory_order_acquire);
        if (r == w)
            return nullptr;

        for (auto i = r; i + 1 != w; ++i)
            sendBack (forward[i % Capacity]);

        auto* const newest = forward[(w - 1) % Capacity];
        forwardRead.store (w, std::memory_order_release);
        return newest;
    }

    /** Consumer. Gives an object back to be freed. False only if both the way back and the parking are
        full, which publish()'s limit rules out for objects that came through takeNewest(). */
    bool retire (T* item) noexcept
    {
        if (item == nullptr)
            return true;

        flushParked();
        return sendBack (item);
    }

    /** Producer. Frees what came back; returns how many. */
    int freeRetired() noexcept
    {
        const auto r = backRead.load (std::memory_order_relaxed);
        const auto w = backWrite.load (std::memory_order_acquire);
        auto freed = 0;

        for (auto i = r; i != w; ++i, ++freed)
            delete back[i % Capacity];

        backRead.store (w, std::memory_order_release);
        out -= w - r;
        return freed;
    }

private:
    bool pushBack (T* item) noexcept
    {
        const auto w = backWrite.load (std::memory_order_relaxed);
        if (w - backRead.load (std::memory_order_acquire) == Capacity)
            return false;

        back[w % Capacity] = item;
        backWrite.store (w + 1, std::memory_order_release);
        return true;
    }

    bool sendBack (T* item) noexcept
    {
        if (pushBack (item))
            return true;

        for (auto& slot : parked)
            if (slot == nullptr)
            {
                slot = item;
                return true;
            }

        return false;
    }

    void flushParked() noexcept
    {
        for (auto& slot : parked)
            if (slot != nullptr && pushBack (slot))
                slot = nullptr;
    }

    std::array<T*, Capacity> forward {};
    std::atomic<std::size_t> forwardWrite { 0 }, forwardRead { 0 };

    std::array<T*, Capacity> back {};
    std::atomic<std::size_t> backWrite { 0 }, backRead { 0 };

    std::array<T*, Capacity> parked {}; // the consumer's alone
    std::size_t out = 0;                // the producer's alone: published and not yet freed
};

} // namespace synombie::engine
