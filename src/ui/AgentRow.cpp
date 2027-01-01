#include "synombie/ui/AgentRow.h"

namespace synombie::ui
{

AgentRow rowFor (const juce::String& appName, const engine::AgentApps::Status& status, bool isOn, bool gotPage)
{
    using State = engine::AgentApps::Status::State;
    using engine::SignIn;
    const RowButton test { RowAction::test, "Test" };
    const RowButton again { RowAction::connect, "Connect again" };

    // The first that fits, as in the design's table: what has to happen first comes first.
    if (status.signingIn)
        return { "Finish signing in in your browser", Tone::next, { RowAction::cancelSignIn, "Cancel" }, {} };
    if (status.state == State::looking)
        return { "Checking...", Tone::idle, {}, {} };
    if (status.state == State::notFound)
        return { "Not installed",
                 Tone::idle,
                 gotPage ? RowButton { RowAction::checkAgain, "Check again" }
                         : RowButton { RowAction::get, "Get " + appName },
                 {} };
    if (status.state == State::working)
        return { "Connecting...", Tone::next, {}, {} };
    if (status.expired)
        return { "Connection expired. Connect again", Tone::attention, again, {} };
    if (! isOn && (status.state == State::setUp || status.state == State::connected))
        return { "SYNOMBIE is turned off", Tone::attention, { RowAction::turnOn, "Turn on" }, {} };
    if (status.state == State::connected)
        return { "Connected", Tone::good, test, again };
    if (status.signIn == SignIn::no)
        return { "Sign-in needed",
                 Tone::attention,
                 { RowAction::signIn, "Sign in" },
                 status.state == State::setUp
                     ? again
                     : RowButton { RowAction::connect, "Connect anyway" } }; // the app may be wrong about it
    if (status.state == State::setUp)
        return { "Almost done. Open a new chat in " + appName + " and ask for a sound", Tone::attention, test, again };
    if (! status.problem.empty())
        return { "Could not connect", Tone::bad, { RowAction::connect, "Try again" }, {} };
    return { status.signIn == SignIn::yes ? juce::String ("Ready. Press Connect")
                                          : "Ready. Press Connect (sign in to " + appName + " first)",
             Tone::next,
             { RowAction::connect, "Connect" },
             {} };
}

} // namespace synombie::ui
