#pragma once

#include "synombie/engine/AgentApps.h"

#include <juce_core/juce_core.h>

namespace synombie::ui
{

/** What the dot before an app's line says; the line says it in words. */
enum class Tone
{
    idle,      // grey: nothing to do here
    next,      // silver: on its way
    attention, // amber: something is left to do
    good,      // green
    bad        // amber: it did not work
};

enum class RowAction
{
    none,
    get,
    checkAgain,
    signIn,
    cancelSignIn,
    connect,
    cancelConnect, // the "no" beside the second press
    test,
    turnOn
};

struct RowButton
{
    RowAction action = RowAction::none;
    juce::String text;
    bool operator== (const RowButton&) const = default;
};

/** One AI app in the Connect panel: how it stands, and the next step. */
struct AgentRow
{
    juce::String line;
    Tone tone = Tone::idle;
    RowButton first, second;
};

/** The words and buttons for an app's status (docs/plans/2027-01-01-connect-messages-design.md has the table).
    `isOn` says whether SYNOMBIE's endpoint runs, `gotPage` whether the app's page was opened from here. */
AgentRow rowFor (const juce::String& appName, const engine::AgentApps::Status& status, bool isOn, bool gotPage);

} // namespace synombie::ui
