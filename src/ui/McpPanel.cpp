#include "synombie/ui/McpPanel.h"

#include <algorithm>
#include <utility>

namespace synombie::ui
{

namespace
{
using State = engine::AgentApps::Status::State;

constexpr int row = 24;
constexpr int gap = 4;
constexpr int padding = 6;
constexpr int nameWidth = 110;
constexpr int buttonWidth = 110;
constexpr int testWidth = 70;
constexpr int copyWidth = 160;

juce::String readable (std::string_view text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}
} // namespace

McpPanel::McpPanel (engine::SynthProcessor& p)
    : onCopy ([] (const juce::String& line) { juce::SystemClipboard::copyTextToClipboard (line); }),
      processor (p)
{
    const auto add = [this] (juce::Component& component, const juce::String& id)
    {
        component.setComponentID (id);
        addChildComponent (component);
    };
    add (toggleButton, "toggle");
    add (newTokenButton, "newToken");
    add (status, "status");
    toggleButton.setVisible (true);
    status.setVisible (true);
    status.setJustificationType (juce::Justification::topLeft);
    status.setMinimumHorizontalScale (1.0f);
    toggleButton.onClick = [this] { toggle(); };
    newTokenButton.onClick = [this] { newToken(); };
    newTokenButton.setTooltip ("Makes a new private code (the MCP token). Every app connected so far has to be "
                               "connected again.");

    for (const auto app : engine::agentApps)
    {
        auto& r = rowOf (app);
        const auto id = juce::String (app == engine::AgentApp::claudeCode ? "claudeCode" : "antigravity");
        const auto name = readable (engine::nameOf (app));
        add (r.name, id + "Name");
        add (r.state, id + "State");
        add (r.connect, id + "Connect");
        add (r.test, id + "Test");
        add (r.copy, id + "Copy");
        r.name.setText (name, juce::dontSendNotification);
        r.copy.setButtonText ("Copy " + name + " line");
        r.copy.setTooltip ("For when Connect does not work: a line to paste into a terminal, once.");
        r.connect.setTitle ("Connect " + name);
        r.test.setTitle ("Test the connection to " + name);
        r.test.setTooltip ("Checks that SYNOMBIE answers as it should.");
        for (auto* always : std::initializer_list<juce::Component*> { &r.name, &r.state, &r.copy })
            always->setVisible (true);
        r.connect.onClick = [this, app] { connect (app); };
        r.test.onClick = [this] { test(); };
        r.copy.onClick = [this, app] { copy (app); };
    }
    refresh();
}

void McpPanel::startAfresh()
{
    asked.reset();
    asksForToken = false;
    showsTest = false;
    note.clear();
}

void McpPanel::toggle()
{
    startAfresh();
    auto& hub = processor.getMcpHub();
    hub.switchOn (! hub.getServer().isRunning());
    hub.lookForApps();
    refresh();
}

void McpPanel::newToken()
{
    const bool sure = asksForToken;
    startAfresh();
    asksForToken = ! sure;
    if (sure)
    {
        processor.getMcpHub().renewToken();
        if (processor.getMcpHub().getProblem().isEmpty())
            note = "The old code no longer works. Connect your apps again.";
    }
    refresh();
}

void McpPanel::connect (engine::AgentApp app)
{
    const bool sure = asked == app;
    startAfresh();
    if (sure)
    {
        last = app;
        note = processor.getMcpHub().connectApp (app);
    }
    else
        asked = app;
    refresh();
}

void McpPanel::copy (engine::AgentApp app)
{
    startAfresh();
    if (const auto line = processor.getMcpHub().lineFor (app, note); line.isNotEmpty())
    {
        onCopy (line);
        note = "Copied. It holds a private code: paste it into a terminal only.";
    }
    refresh();
}

void McpPanel::test()
{
    startAfresh();
    showsTest = true;
    processor.getMcpHub().testConnection();
    refresh();
}

void McpPanel::reopen()
{
    startAfresh();
    processor.getMcpHub().lookForApps();
    refresh();
}

void McpPanel::showRow (engine::AgentApp app)
{
    const auto state = processor.getMcpHub().getApps().status (app).state;
    const bool isOn = processor.getMcpHub().getServer().isRunning();
    const bool isSetUp = state == State::setUp || state == State::connected;
    const bool asks = asked == app && (state == State::found || isSetUp);
    const auto name = readable (engine::nameOf (app));

    juce::String text;
    if (asks)
        text = isSetUp ? "Connect " + name + " again?" : "Add SYNOMBIE to " + name + "?";
    else if (isSetUp && ! isOn)
        text = "Set up, but SYNOMBIE is turned off";
    else
        switch (state)
        {
            case State::looking:
                text = "Looking...";
                break;
            case State::notFound:
                text = "Not found on this computer";
                break;
            case State::found:
                text = "Found on this computer";
                break;
            case State::working:
                text = "Connecting...";
                break;
            case State::setUp:
                text = "Added. Open a new chat in " + name + ".";
                break;
            case State::connected:
                text = "Connected";
                break;
        }

    auto& r = rowOf (app);
    r.state.setText (text, juce::dontSendNotification);
    r.connect.setButtonText (isSetUp ? (asks ? "Yes, connect" : "Connect again") : asks ? "Yes, add it" : "Connect");
    r.connect.setVisible (state == State::found || isSetUp);
    r.test.setVisible (isSetUp && isOn);
}

juce::String McpPanel::statusText() const
{
    const auto& hub = processor.getMcpHub();
    if (asksForToken)
        return "Every app connected so far is cut off until you connect it again. Go on?";
    if (note.isNotEmpty())
        return note;
    if (showsTest)
        return readable (hub.getApps().testResult());
    if (hub.getProblem().isNotEmpty())
        return hub.getProblem();

    if (last.has_value())
        if (const auto now = hub.getApps().status (*last); now.state == State::found && ! now.problem.empty())
            return readable (now.problem);

    const auto any = [&hub] (std::initializer_list<State> states)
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
                                                        : "Off. Press Connect to let an AI app turn the knobs for you.";
    if (any ({ State::setUp }))
        return "Try asking: \"Make a dark reese bass in SYNOMBIE.\" If the app does not know SYNOMBIE, restart it.";
    return "On. Your AI apps can reach every open SYNOMBIE.";
}

void McpPanel::refresh()
{
    const bool isOn = processor.getMcpHub().getServer().isRunning();
    toggleButton.setButtonText (isOn ? "Turn off" : "Turn on");
    newTokenButton.setButtonText (asksForToken ? "Yes, new token" : "New token");
    newTokenButton.setVisible (isOn);
    for (const auto app : engine::agentApps)
        showRow (app);
    status.setText (statusText(), juce::dontSendNotification);
}

void McpPanel::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId)); // it lies over the knobs
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Connect your AI app", getLocalBounds().reduced (padding).removeFromTop (row),
                juce::Justification::centredLeft);
}

void McpPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    toggleButton.setBounds (area.removeFromTop (row).removeFromRight (buttonWidth)); // the title is left of it

    for (auto& r : rows)
    {
        area.removeFromTop (gap);
        auto line = area.removeFromTop (row);
        r.name.setBounds (line.removeFromLeft (nameWidth));
        r.connect.setBounds (line.removeFromRight (buttonWidth));
        line.removeFromRight (gap);
        r.test.setBounds (line.removeFromRight (testWidth));
        r.state.setBounds (line);
    }

    auto bottom = area.removeFromBottom (row);
    for (auto& r : rows)
    {
        r.copy.setBounds (bottom.removeFromLeft (copyWidth));
        bottom.removeFromLeft (gap);
    }
    newTokenButton.setBounds (bottom.removeFromRight (buttonWidth));
    area.removeFromTop (gap);
    area.removeFromBottom (gap);
    status.setBounds (area);
}

} // namespace synombie::ui
