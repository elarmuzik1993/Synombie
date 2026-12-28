#pragma once

#include "synombie/dsp/ModRoutes.h"
#include "synombie/engine/LockFreeHandOver.h"
#include "synombie/engine/SongTempo.h"
#include "synombie/patch/Patch.h"
#include "synombie/patch/Preset.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <nlohmann/json.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace synombie::engine
{

/** The mod routes and drawn LFO shapes on their way from the patch model to the audio thread (R20, R21). */
using ModulationHandOver = LockFreeHandOver<dsp::VoiceModulation>;

/** One instance's patch model (TDD "Patch model") and its host parameters, kept in step. Message
    thread only, or holding its lock (HostCallLock); the audio thread still reads the parameters'
    atomics and never sees this. What is not a parameter, the mod routes and drawn LFO shapes, goes out through the
    hand-over, after the knobs of the same edit (R16); when it is full the newest wait for
    the next timer tick (R27).

    The patch model is the only writer of patch state. Tool calls, presets and undo edit it
    through edit(), which then sets the host parameters that changed, one gesture each. Values
    that move on the host side (the knob page, automation, a host's own preset) are taken in by
    pullFromHost(), 30 times a second and before every edit, as follow() (PAT-06): no undo step,
    kept when an AI turn is rejected or undone. */
class PatchBinding final : private juce::Timer
{
public:
    PatchBinding (juce::AudioProcessorValueTreeState& parameters, ModulationHandOver& modulation,
                  const SongTempo& tempo);
    ~PatchBinding() override;

    const patch::Patch& patch() const noexcept { return model; }

    /** The song the patch plays in, for whoever renders it offline. Any thread. */
    render::Tempo songTempo() const noexcept { return tempo.get(); }

    /** Runs `change` on the patch model, the host's latest values taken in first, then sets the
        host parameters it changed, and tells the host when the rest of the patch changed, or it could close the
        project without offering to save. Returns what `change` returns. */
    template<typename Change>
    auto edit (Change&& change)
    {
        pullFromHost();
        const auto before = model.state();
        auto result = std::forward<Change> (change) (model);
        pushToHost (true);
        publishModulation();
        tellHostOfTheRest (before);
        return result;
    }

    /** Adds a mod route or changes its amount, and removes one, as Patch's own do. For the MCP
        tools and the editor, which never edits a patch itself. */
    patch::EditResult addModulation (std::string_view source, std::string_view target, const nlohmann::json& amount);
    patch::EditResult removeModulation (std::string_view source, std::string_view target);

    /** Draws an LFO's shape, as Patch's own does, and with `shape` then sets lfo*.shape to that value, all in
        one edit: for the editor's drawing panel, whose undo may lead back to another shape. */
    patch::EditResult setLfoPoints (std::string_view lfo, std::span<const patch::LfoPoint> points,
                                    std::optional<double> shape = {});

    /** Takes in every host parameter that moved since it was last seen. */
    void pullFromHost();

    /** The patch as a sparse preset (SCH-04): the plugin state a DAW project keeps (HST-03). */
    std::string toPresetJson();

    /** Replaces the patch with a preset's, history cleared, and sets every host parameter to it.
        When the preset is refused nothing changes. */
    patch::LoadedPreset loadPresetJson (std::string_view text);

private:
    void timerCallback() override;
    void pushToHost (bool asGesture);
    void takeHostValues(); // pullFromHost(), also for the constructor, which some hosts run on another thread
    void publishModulation();
    void tellHostOfTheRest (const patch::PatchState& before);
    double hostValue (std::size_t index) const;

    juce::AudioProcessor& processor;
    std::vector<juce::RangedAudioParameter*> parameters; // in schema order, owned by the processor
    std::vector<double> seenOnHost;                      // each parameter's value when last pulled or pushed
    std::vector<double> pushed;                          // the patch value the host was last given or followed
    patch::Patch model;
    ModulationHandOver& handOver;
    const SongTempo& tempo;
    // What the audio thread was last given.
    std::vector<patch::ModRoute> publishedRoutes;
    decltype (patch::PatchState::lfoPoints) publishedShapes;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PatchBinding)
};

} // namespace synombie::engine
