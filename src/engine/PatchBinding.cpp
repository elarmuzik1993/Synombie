#include "synombie/engine/PatchBinding.h"

#include "synombie/engine/Parameters.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/render/Modulation.h"
#include "synombie/schema/Schema.h"

#include <cmath>
#include <limits>

namespace synombie::engine
{

PatchBinding::PatchBinding (juce::AudioProcessorValueTreeState& state, ModulationHandOver& modulation,
                            const SongTempo& hostTempo)
    : processor (state.processor),
      handOver (modulation),
      tempo (hostTempo)
{
    for (const auto& spec : schema::parameters())
    {
        auto* parameter = state.getParameter (params::idFor (spec.id).getParamID());
        jassert (parameter != nullptr); // the layout is made from the same table
        parameters.push_back (parameter);
    }

    seenOnHost.assign (parameters.size(), std::numeric_limits<double>::quiet_NaN());
    pushed = model.state().values;
    takeHostValues(); // whatever the host holds now becomes the patch
    startTimerHz (30);
}

PatchBinding::~PatchBinding()
{
    stopTimer();
}

void PatchBinding::timerCallback()
{
    pullFromHost();
    publishModulation();
}

void PatchBinding::publishModulation()
{
    JUCE_ASSERT_MESSAGE_MANAGER_IS_LOCKED
    handOver.freeRetired();
    const auto& now = model.state();
    if (now.mods == publishedRoutes && now.lfoPoints == publishedShapes)
        return;
    auto next = std::make_unique<dsp::VoiceModulation> (render::voiceModulation (now));
    if (! handOver.publish (next))
        return;
    publishedRoutes = now.mods;
    publishedShapes = now.lfoPoints;
}

void PatchBinding::tellHostOfTheRest (const patch::PatchState& before)
{
    const auto& now = model.state();
    if (now.mods == before.mods && now.lfoPoints == before.lfoPoints && now.wavetableScripts == before.wavetableScripts
        && now.meta == before.meta)
        return; // a knob's own change notice is enough
    processor.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}.withNonParameterStateChanged (true));
}

double PatchBinding::hostValue (std::size_t index) const
{
    const auto* parameter = parameters[index];
    return parameter == nullptr ? model.state().values[index]
                                : static_cast<double> (parameter->convertFrom0to1 (parameter->getValue()));
}

void PatchBinding::pullFromHost()
{
    JUCE_ASSERT_MESSAGE_MANAGER_IS_LOCKED
    takeHostValues();
}

void PatchBinding::takeHostValues()
{
    for (std::size_t i = 0; i < parameters.size(); ++i)
    {
        const auto value = hostValue (i);
        if (juce::exactlyEqual (value, seenOnHost[i])) // the host's own value: float rounding never loops
            continue;
        seenOnHost[i] = value;
        // A float through a range comes back a little off (300 ms as 299.99994). A knob at its
        // default takes the default itself, or it would count as changed in get_patch and presets.
        const auto initial = schema::parameters()[i].defaultValue;
        const auto* parameter = parameters[i];
        const auto atDefault = parameter != nullptr
            && std::abs (parameter->getValue() - parameter->convertTo0to1 (static_cast<float> (initial))) < 1.0e-6f;
        model.follow (i, atDefault ? initial : value);
        pushed[i] = model.state().values[i];
    }
}

void PatchBinding::pushToHost (bool asGesture)
{
    JUCE_ASSERT_MESSAGE_MANAGER_IS_LOCKED
    for (std::size_t i = 0; i < parameters.size(); ++i)
    {
        const auto value = model.state().values[i];
        if (juce::exactlyEqual (value, pushed[i]) || parameters[i] == nullptr)
            continue;

        auto* parameter = parameters[i];
        const auto normalised = parameter->convertTo0to1 (static_cast<float> (value));
        if (asGesture)
            parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (normalised);
        if (asGesture)
            parameter->endChangeGesture();

        pushed[i] = value;
        seenOnHost[i] = hostValue (i);
    }
}

patch::EditResult PatchBinding::addModulation (std::string_view source, std::string_view target,
                                               const nlohmann::json& amount)
{
    return edit ([&] (patch::Patch& p) { return p.addModulation (source, target, amount); });
}

patch::EditResult PatchBinding::removeModulation (std::string_view source, std::string_view target)
{
    return edit ([&] (patch::Patch& p) { return p.removeModulation (source, target); });
}

patch::EditResult PatchBinding::setLfoPoints (std::string_view lfo, std::span<const patch::LfoPoint> points,
                                              std::optional<double> shape)
{
    return edit (
        [&] (patch::Patch& p)
        {
            auto result = p.setLfoPoints (lfo, patch::toJson (points));
            const auto id = std::string (lfo) + ".shape";
            if (const auto index = patch::indexOf (id); result.ok() && shape && index)
            {
                const std::vector<patch::ParamEdit> back {
                    { id, patch::toJsonValue (schema::parameters()[*index], *shape) }
                };
                p.setParams (back);
            }
            return result;
        });
}

std::string PatchBinding::toPresetJson()
{
    pullFromHost();
    return patch::toPresetJson (model.state());
}

patch::LoadedPreset PatchBinding::loadPresetJson (std::string_view text)
{
    JUCE_ASSERT_MESSAGE_MANAGER_IS_LOCKED
    auto loaded = patch::fromPresetJson (text);
    if (! loaded.ok())
        return loaded;

    model.reset (loaded.state);
    pushed.assign (parameters.size(), std::numeric_limits<double>::quiet_NaN()); // every one goes out
    pushToHost (false);                                                          // restoring state is no user gesture
    publishModulation();
    return loaded;
}

} // namespace synombie::engine
