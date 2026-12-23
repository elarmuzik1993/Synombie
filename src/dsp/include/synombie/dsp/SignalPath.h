#pragma once

#include "synombie/dsp/Delay.h"
#include "synombie/dsp/Drive.h"
#include "synombie/dsp/RealTime.h"
#include "synombie/dsp/Reverb.h"
#include "synombie/dsp/VoicePool.h"

namespace synombie::dsp
{

/** The effects' knobs (RDD ENG-06, ENG-15), handed over once per block beside the voices'. */
struct EffectSettings
{
    DriveSettings drive {};
    DelaySettings delay {};
    ReverbSettings reverb {};
};

/** The instrument's sound before the master volume, in the prototype's order: the voices, then one
    drive, one delay and one reverb on their sum. The plugin and the offline render both play through it.

    The voices share the drive, so its mod routes take the newest note's sources
    (VoicePool::driveModulation()). prepare() allocates the delay and reverb lines; the rest is real-time safe. */
class SignalPath
{
public:
    void prepare (double sampleRate);

    /** Silences the voices, the delay and the reverb; the next block's settings apply without a glide. */
    void reset() noexcept;

    /** For notes and the mod wheel. */
    [[nodiscard]] VoicePool& voices() noexcept { return pool; }

    /** Renders numSamples into left and right, which hold silence on the way in. */
    void process (const VoiceSettings& voiceSettings, const EffectSettings& effects, float* left, float* right,
                  int numSamples) noexcept SYNOMBIE_NONBLOCKING;

private:
    VoicePool pool;
    Drive drive;
    Delay delay;
    Reverb reverb;
};

} // namespace synombie::dsp
