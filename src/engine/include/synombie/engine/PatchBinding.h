#pragma once

#include "synombie/patch/Patch.h"
#include "synombie/patch/Preset.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace synombie::engine
{

/** One instance's patch model (TDD "Patch model") and its host parameters, kept in step. Message
    thread only; the audio thread still reads the parameters' atomics and never sees this.

    The patch model is the only writer of patch state. Tool calls, presets and undo edit it
    through edit(), which then sets the host parameters that changed, one gesture each. Values
    that move on the host side (the knob page, automation, a host's own preset) are taken in by
    pullFromHost(), 30 times a second and before every edit, as follow() (PAT-06): no undo step,
    kept when an AI turn is rejected. */
class PatchBinding final : private juce::Timer
{
public:
    explicit PatchBinding (juce::AudioProcessorValueTreeState& parameters);
    ~PatchBinding() override;

    const patch::Patch& patch() const noexcept { return model; }

    /** Runs `change` on the patch model, the host's latest values taken in first, then sets the
        host parameters it changed. Returns what `change` returns. */
    template<typename Change>
    auto edit (Change&& change)
    {
        pullFromHost();
        auto result = std::forward<Change> (change) (model);
        pushToHost (true);
        return result;
    }

    /** Takes in every host parameter that moved since it was last seen. */
    void pullFromHost();

    /** The patch as a sparse preset (SCH-04): the plugin state a DAW project keeps (HST-03). */
    std::string toPresetJson();

    /** Replaces the patch with a preset's, history cleared, and sets every host parameter to it.
        When the preset is refused nothing changes. */
    patch::LoadedPreset loadPresetJson (std::string_view text);

private:
    void timerCallback() override { pullFromHost(); }
    void pushToHost (bool asGesture);
    double hostValue (std::size_t index) const;

    std::vector<juce::RangedAudioParameter*> parameters; // in schema order, owned by the processor
    std::vector<double> seenOnHost;                      // each parameter's value when last pulled or pushed
    std::vector<double> pushed;                          // the patch value the host was last given or followed
    patch::Patch model;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PatchBinding)
};

} // namespace synombie::engine
