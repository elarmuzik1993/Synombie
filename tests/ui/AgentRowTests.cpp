// What the Connect panel says about an AI app, and the next step it offers (MCP-05): the design's table, line by line.
#include "synombie/ui/AgentRow.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace synombie;
using engine::SignIn;
using ui::RowAction;
using ui::RowButton;
using ui::Tone;
using Status = engine::AgentApps::Status;
using State = Status::State;

namespace
{
struct Expected
{
    Status status;
    bool isOn;
    juce::String line;
    Tone tone;
    RowButton first, second;
};

void check (const Expected& e, bool gotPage = false)
{
    INFO (e.line);
    const auto row = ui::rowFor ("X", e.status, e.isOn, gotPage);
    CHECK (row.line == e.line);
    CHECK (row.tone == e.tone);
    CHECK (row.first == e.first);
    CHECK (row.second == e.second);
}

const RowButton none;
const RowButton connect { RowAction::connect, "Connect" };
const RowButton connectAgain { RowAction::connect, "Connect again" };
const RowButton connectAnyway { RowAction::connect, "Connect anyway" };
const RowButton signIn { RowAction::signIn, "Sign in" };
const RowButton test { RowAction::test, "Test" };
const RowButton turnOn { RowAction::turnOn, "Turn on" };
const juce::String almost ("Almost done. Open a new chat in X and ask for a sound");
const juce::String expired ("Connection expired. Connect again");
} // namespace

TEST_CASE ("each state of an app has its line and its next step (MCP-05)", "[ui][connect]")
{
    for (const auto& e : std::vector<Expected> {
             { { State::looking, {} }, true, "Checking...", Tone::idle, none, none },
             { { State::notFound, {} }, true, "Not installed", Tone::idle, { RowAction::get, "Get X" }, none },
             { { State::found, {}, SignIn::no, true },
               true,
               "Finish signing in in your browser",
               Tone::next,
               { RowAction::cancelSignIn, "Cancel" },
               none },
             { { State::working, {}, SignIn::yes }, true, "Connecting...", Tone::next, none, none },
             { { State::found, {}, SignIn::yes, false, true }, true, expired, Tone::attention, connectAgain, none },
             { { State::setUp, {}, SignIn::yes }, false, "SYNOMBIE is turned off", Tone::attention, turnOn, none },
             { { State::connected, {}, SignIn::yes }, false, "SYNOMBIE is turned off", Tone::attention, turnOn, none },
             { { State::connected, {}, SignIn::yes }, true, "Connected", Tone::good, test, connectAgain },
             { { State::found, {}, SignIn::no }, true, "Sign-in needed", Tone::attention, signIn, connectAnyway },
             { { State::setUp, {}, SignIn::yes }, true, almost, Tone::attention, test, connectAgain },
             { { State::found, "Why.", SignIn::yes },
               true,
               "Could not connect",
               Tone::bad,
               { RowAction::connect, "Try again" },
               none },
             { { State::found, {}, SignIn::unknown },
               true,
               "Ready. Press Connect (sign in to X first)",
               Tone::next,
               connect,
               none },
             { { State::found, {}, SignIn::yes }, false, "Ready. Press Connect", Tone::next, connect, none },
         })
        check (e);
}

TEST_CASE ("where two lines fit an app, the one that helps first is shown (MCP-05)", "[ui][connect]")
{
    check ({ { State::connected, {}, SignIn::no }, true, "Connected", Tone::good, test, connectAgain });
    check ({ { State::setUp, {}, SignIn::no }, true, "Sign-in needed", Tone::attention, signIn, connectAgain });
    check ({ { State::looking, {}, SignIn::no, true }, // the panel was opened again meanwhile
             true,
             "Finish signing in in your browser",
             Tone::next,
             { RowAction::cancelSignIn, "Cancel" },
             none });
    check ({ { State::setUp, {}, SignIn::no }, false, "SYNOMBIE is turned off", Tone::attention, turnOn, none });
    check ({ { State::found, {}, SignIn::no, false, true }, false, expired, Tone::attention, connectAgain, none });
    check ({ { State::found, "Why.", SignIn::no }, true, "Sign-in needed", Tone::attention, signIn, connectAnyway });
    check ({ { State::notFound, {}, SignIn::unknown, false, true },
             true,
             "Not installed",
             Tone::idle,
             { RowAction::checkAgain, "Check again" },
             none },
           true);
}
