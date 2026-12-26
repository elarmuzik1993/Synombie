#pragma once

#include "synombie/render/Tempo.h"

#include <atomic>

namespace synombie::engine
{

/** The song's tempo as the host last told it: the audio thread writes it once per block, any thread
    reads it, so the ears and previews hear a synced LFO as the user does. The two numbers may be from
    different blocks for a moment, which only a render started on a change of both could notice. */
class SongTempo
{
public:
    void set (const render::Tempo& tempo) noexcept
    {
        bpm.store (tempo.bpm, std::memory_order_relaxed);
        beatsPerBar.store (tempo.beatsPerBar, std::memory_order_relaxed);
    }

    [[nodiscard]] render::Tempo get() const noexcept
    {
        return { bpm.load (std::memory_order_relaxed), beatsPerBar.load (std::memory_order_relaxed) };
    }

private:
    static_assert (std::atomic<double>::is_always_lock_free, "AUDIO-THREAD.md R71");
    std::atomic<double> bpm { render::Tempo {}.bpm };
    std::atomic<double> beatsPerBar { render::Tempo {}.beatsPerBar };
};

} // namespace synombie::engine
