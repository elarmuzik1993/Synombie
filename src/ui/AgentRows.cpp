#include "synombie/ui/AgentRows.h"

#include <algorithm>
#include <initializer_list>
#include <string_view>

namespace synombie::ui
{

namespace
{
using State = engine::AgentApps::Status::State;

constexpr int buttonHeight = 24;
constexpr int buttonWidth = 110;
constexpr int gap = 4;
constexpr int nameWidth = 110;
constexpr int wideRow = 40;  // two lines of text
constexpr int nameLine = 18; // narrow: over the two lines
constexpr int narrowRow = 2 * buttonHeight + gap;
constexpr int narrowGap = 8;
constexpr int dotSize = 8;
constexpr int dotGap = 2; // the text has a border of its own

juce::String readable (std::string_view text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

juce::Colour colourOf (Tone tone)
{
    switch (tone)
    {
        case Tone::idle:
            break;
        case Tone::next:
            return juce::Colour (0xff5aa9e6);
        case Tone::attention:
            return juce::Colour (0xffe6c35a);
        case Tone::good:
            return juce::Colour (0xff5fc98a);
        case Tone::bad:
            return juce::Colour (0xffe66a6a);
    }
    return juce::Colour (0xff8a9099);
}
} // namespace

juce::String idOf (engine::AgentApp app)
{
    switch (app)
    {
        case engine::AgentApp::claudeCode:
            return "claudeCode";
        case engine::AgentApp::antigravity:
            return "antigravity";
        case engine::AgentApp::codex:
            break;
    }
    return "codex";
}

juce::String nameFor (engine::AgentApp app)
{
    return readable (engine::nameOf (app));
}

AgentRows::AgentRows (engine::McpHub& mcpHub, Layout as)
    : onOpen ([] (const juce::URL& page) { page.launchInDefaultBrowser(); }),
      hub (mcpHub),
      layout (as)
{
    const auto add = [this] (juce::Component& component, const juce::String& id)
    {
        component.setComponentID (id);
        addChildComponent (component);
    };
    for (const auto app : engine::agentApps)
    {
        auto& r = rowOf (app);
        const auto id = idOf (app);
        add (r.name, id + "Name");
        add (r.state, id + "State");
        add (r.first, id + "First");
        add (r.second, id + "Second");
        r.state.setMinimumHorizontalScale (1.0f); // it has two lines instead
        if (layout == Layout::narrow)
        {
            r.name.setBorderSize (juce::BorderSize<int> (0, 5, 0, 5));
            r.state.setBorderSize (juce::BorderSize<int> (0, 5, 0, 5));
            r.state.setFont (juce::FontOptions (13.0f));
            r.state.setJustificationType (juce::Justification::topLeft);
        }
        r.name.setText (nameFor (app), juce::dontSendNotification);
        r.name.setVisible (true);
        r.state.setVisible (true);
        r.first.onClick = [this, app] { press (app, rowOf (app).shown.first.action); };
        r.second.onClick = [this, app] { press (app, rowOf (app).shown.second.action); };
    }
    refresh();
}

int AgentRows::heightFor (Layout layout)
{
    const auto count = static_cast<int> (engine::agentApps.size());
    return layout == Layout::wide ? count * wideRow + (count - 1) * gap : count * narrowRow + (count - 1) * narrowGap;
}

void AgentRows::startAfresh()
{
    asked.reset();
    showsTest = false;
    waitsForSignIn = false;
    note.clear();
}

void AgentRows::say (const juce::String& words)
{
    note = words;
}

void AgentRows::press (engine::AgentApp app, RowAction action)
{
    if (action == RowAction::none)
        return;
    const bool sure = asked == app;
    startAfresh();
    switch (action)
    {
        case RowAction::none:
            break;
        case RowAction::connect:
            if (sure)
                connect (app);
            else
                asked = app;
            break;
        case RowAction::cancelConnect:
            break; // startAfresh() forgot the question
        case RowAction::test:
            showsTest = true;
            hub.testConnection();
            break;
        case RowAction::turnOn:
            hub.switchOn (true);
            hub.lookForApps();
            break;
        case RowAction::get:
            rowOf (app).gotPage = true;
            onOpen (juce::URL (readable (engine::pageOf (app))));
            break;
        case RowAction::checkAgain:
            hub.lookForApps();
            break;
        case RowAction::signIn:
            signIn (app);
            break;
        case RowAction::cancelSignIn:
            hub.getApps().cancelSignIn();
            break;
    }
    refresh();
    if (onPress != nullptr)
        onPress();
}

void AgentRows::connect (engine::AgentApp app)
{
    last = app;
    note = hub.connectApp (app);
}

void AgentRows::signIn (engine::AgentApp app)
{
    waitsForSignIn = std::any_of (engine::agentApps.begin(), engine::agentApps.end(),
                                  [this] (auto other) { return hub.getApps().status (other).signingIn; });
    if (waitsForSignIn) // one at a time
        return;
    last = app;
    hub.getApps().signIn (app);
}

void AgentRows::reopen()
{
    startAfresh();
    for (auto& r : rows)
        r.gotPage = false;
    hub.lookForApps();
    refresh();
}

void AgentRows::showRow (engine::AgentApp app)
{
    auto& r = rowOf (app);
    const auto name = nameFor (app);
    const auto now = hub.getApps().status (app);
    auto view = rowFor (name, now, hub.getServer().isRunning(), r.gotPage);

    if (asked == app && (view.first.action == RowAction::connect || view.second.action == RowAction::connect))
    {
        const bool again = now.expired || now.state == State::setUp || now.state == State::connected;
        view.line = again ? "Connect " + name + " again?" : "Add SYNOMBIE to " + name + "?";
        view.first = { RowAction::connect, again ? "Yes, connect" : "Yes, add it" };
        view.second = { RowAction::cancelConnect, "Cancel" };
    }

    if (r.shown.tone != view.tone)
        repaint();
    r.shown = view;
    r.state.setText (view.line, juce::dontSendNotification);
    const auto show = [&] (juce::TextButton& button, const RowButton& as)
    {
        button.setVisible (as.action != RowAction::none);
        button.setButtonText (as.text);
        button.setTitle (as.text + ": " + name); // every row has the same words
        button.setDescription (view.line);
        button.setTooltip (as.action == RowAction::test ? "Checks that SYNOMBIE answers as it should." : "");
    };
    show (r.first, view.first);
    show (r.second, view.second);
}

juce::String AgentRows::message() const
{
    if (note.isNotEmpty())
        return note;
    if (showsTest)
        return readable (hub.getApps().testResult());
    if (hub.getProblem().isNotEmpty())
        return hub.getProblem();

    if (const auto taken = hub.getAddressProblem(); taken.isNotEmpty())
        return taken;
    if (waitsForSignIn)
        for (const auto app : engine::agentApps)
            if (hub.getApps().status (app).signingIn)
                return "Finish signing in to " + nameFor (app) + " first, or cancel it.";

    const auto problemOf = [this] (engine::AgentApp app)
    {
        const auto now = hub.getApps().status (app);
        return readable (now.problem.empty() ? now.signInProblem : now.problem);
    };
    if (last.has_value() && problemOf (*last).isNotEmpty())
        return problemOf (*last);
    if (! last.has_value() || hub.getApps().status (*last).state != State::setUp) // else what to ask it comes first
        for (const auto app : engine::agentApps)
            if (problemOf (app).isNotEmpty())
                return problemOf (app);

    const auto any = [this] (std::initializer_list<State> states)
    {
        return std::any_of (engine::agentApps.begin(), engine::agentApps.end(),
                            [&] (engine::AgentApp app)
                            {
                                const auto state = hub.getApps().status (app).state;
                                return std::find (states.begin(), states.end(), state) != states.end();
                            });
    };
    if (! hub.getServer().isRunning())
        return any ({ State::setUp, State::connected }) ? "Off. Press Turn on to let your AI apps reach SYNOMBIE."
                                                        : "Off. It turns on when you connect an app.";
    juce::String signedOut; // an app that is set up, and says so
    for (const auto app : engine::agentApps)
        if (const auto now = hub.getApps().status (app); now.state == State::setUp)
        {
            if (now.signIn != engine::SignIn::no)
            {
                const juce::String restart ("If the app does not know SYNOMBIE, restart it.");
                return layout == Layout::narrow ? restart // the view says what to ask itself
                                                : "Try asking: \"Make a dark reese bass in SYNOMBIE.\" " + restart;
            }
            signedOut = nameFor (app);
        }
    if (signedOut.isNotEmpty())
        return "SYNOMBIE is added to " + signedOut + ". Sign in, or if " + signedOut
            + " already works, ask it for a sound.";
    return any ({ State::connected }) ? "On. Your AI apps can reach every open SYNOMBIE."
                                      : "On. The button beside your app is the next step.";
}

void AgentRows::refresh()
{
    for (const auto app : engine::agentApps)
        showRow (app);
}

void AgentRows::paint (juce::Graphics& g)
{
    for (const auto& r : rows)
    {
        g.setColour (colourOf (r.shown.tone));
        const auto beside = layout == Layout::wide ? r.state.getBounds() : r.name.getBounds();
        g.fillEllipse (
            juce::Rectangle<int> (beside.getX() - dotSize - dotGap, beside.getCentreY() - dotSize / 2, dotSize, dotSize)
                .toFloat());
    }
}

void AgentRows::resized()
{
    auto area = getLocalBounds();
    for (auto& r : rows)
    {
        if (layout == Layout::wide)
        {
            auto line = area.removeFromTop (wideRow);
            area.removeFromTop (gap);
            r.name.setBounds (line.removeFromLeft (nameWidth));
            r.first.setBounds (line.removeFromRight (buttonWidth).withSizeKeepingCentre (buttonWidth, buttonHeight));
            line.removeFromRight (gap);
            r.second.setBounds (line.removeFromRight (buttonWidth).withSizeKeepingCentre (buttonWidth, buttonHeight));
            r.state.setBounds (line.withTrimmedLeft (dotSize + dotGap));
            continue;
        }
        auto line = area.removeFromTop (narrowRow);
        area.removeFromTop (narrowGap);
        auto buttons = line.removeFromRight (buttonWidth);
        r.first.setBounds (buttons.removeFromTop (buttonHeight));
        r.second.setBounds (buttons.removeFromBottom (buttonHeight));
        line.removeFromRight (gap);
        line.removeFromLeft (dotSize + dotGap);
        r.name.setBounds (line.removeFromTop (nameLine));
        r.state.setBounds (line);
    }
}

} // namespace synombie::ui
