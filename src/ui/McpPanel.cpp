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
constexpr int appRow = 40; // two lines of text
constexpr int dotSize = 8;
constexpr int dotGap = 2; // the text has a border of its own
constexpr int copyWidth = 160;
constexpr int calledWidth = 180;

juce::String readable (std::string_view text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

/** What the ids of its row begin with. */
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

McpPanel::McpPanel (engine::SynthProcessor& p)
    : onCopy ([] (const juce::String& line) { juce::SystemClipboard::copyTextToClipboard (line); }),
      onOpen ([] (const juce::URL& page) { page.launchInDefaultBrowser(); }),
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

    add (instanceLabel, "instanceLabel");
    add (instanceName, "instanceName");
    instanceLabel.setVisible (true);
    instanceLabel.setText ("AI apps call this window:", juce::dontSendNotification);
    instanceName.setVisible (true);
    instanceName.setMinimumHorizontalScale (1.0f);
    instanceName.setColour (juce::Label::outlineColourId, findColour (juce::TextEditor::outlineColourId));
    instanceName.setTitle ("What AI apps call this window");
    instanceName.setTooltip ("Tells your SYNOMBIEs apart when several are open. Click to change it; empty gives it the "
                             "track's or the sound's name again.");
    instanceName.setEditable (true);
    instanceName.onTextChange = [this]
    {
        processor.renameInstance (instanceName.getText());
        refresh();
    };

    for (const auto app : engine::agentApps)
    {
        auto& r = rowOf (app);
        const auto id = idOf (app);
        const auto name = readable (engine::nameOf (app));
        add (r.name, id + "Name");
        add (r.state, id + "State");
        add (r.first, id + "First");
        add (r.second, id + "Second");
        add (r.copy, id + "Copy");
        r.state.setMinimumHorizontalScale (1.0f); // it has two lines instead
        r.name.setText (name, juce::dontSendNotification);
        r.copy.setButtonText ("Copy " + name + " line");
        r.copy.setTooltip ("For when Connect does not work: a line to paste into a terminal, once.");
        for (auto* always : std::initializer_list<juce::Component*> { &r.name, &r.state, &r.copy })
            always->setVisible (true);
        r.first.onClick = [this, app] { press (app, rowOf (app).shown.first.action); };
        r.second.onClick = [this, app] { press (app, rowOf (app).shown.second.action); };
        r.copy.onClick = [this, app] { copy (app); };
    }
    refresh();
}

void McpPanel::startAfresh()
{
    asked.reset();
    asksForToken = false;
    showsTest = false;
    waitsForSignIn = false;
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

void McpPanel::press (engine::AgentApp app, RowAction action)
{
    auto& hub = processor.getMcpHub();
    switch (action)
    {
        case RowAction::none:
            return;
        case RowAction::connect:
            connect (app);
            return;
        case RowAction::test:
            test();
            return;
        case RowAction::turnOn:
            toggle();
            return;
        case RowAction::get:
            startAfresh();
            rowOf (app).gotPage = true;
            onOpen (juce::URL (readable (engine::pageOf (app))));
            break;
        case RowAction::checkAgain:
            startAfresh();
            hub.lookForApps();
            break;
        case RowAction::signIn:
            startAfresh();
            waitsForSignIn = std::any_of (engine::agentApps.begin(), engine::agentApps.end(),
                                          [&hub] (auto other) { return hub.getApps().status (other).signingIn; });
            if (! waitsForSignIn) // one at a time
            {
                last = app;
                hub.getApps().signIn (app);
            }
            break;
        case RowAction::cancelSignIn:
            startAfresh();
            hub.getApps().cancelSignIn();
            break;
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
    for (auto& r : rows)
        r.gotPage = false;
    processor.getMcpHub().lookForApps();
    refresh();
}

void McpPanel::showRow (engine::AgentApp app)
{
    auto& r = rowOf (app);
    const auto& hub = processor.getMcpHub();
    const auto name = readable (engine::nameOf (app));
    const auto now = hub.getApps().status (app);
    auto view = rowFor (name, now, hub.getServer().isRunning(), r.gotPage);

    if (asked == app && (view.first.action == RowAction::connect || view.second.action == RowAction::connect))
    {
        const bool again = now.expired || now.state == State::setUp || now.state == State::connected;
        view.line = again ? "Connect " + name + " again?" : "Add SYNOMBIE to " + name + "?";
        view.first = { RowAction::connect, again ? "Yes, connect" : "Yes, add it" };
        view.second = {};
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

    if (const auto taken = hub.getAddressProblem(); taken.isNotEmpty())
        return taken;
    if (waitsForSignIn)
        for (const auto app : engine::agentApps)
            if (hub.getApps().status (app).signingIn)
                return "Finish signing in to " + readable (engine::nameOf (app)) + " first, or cancel it.";

    const auto problemOf = [&hub] (engine::AgentApp app)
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
                                                        : "Off. It turns on when you connect an app.";
    juce::String signedOut; // an app that is set up, and says so
    for (const auto app : engine::agentApps)
        if (const auto now = hub.getApps().status (app); now.state == State::setUp)
        {
            if (now.signIn != engine::SignIn::no)
                return "Try asking: \"Make a dark reese bass in SYNOMBIE.\" If the app does not know SYNOMBIE, restart "
                       "it.";
            signedOut = readable (engine::nameOf (app));
        }
    if (signedOut.isNotEmpty())
        return "SYNOMBIE is added to " + signedOut + ". Sign in, or if " + signedOut
            + " already works, ask it for a sound.";
    return any ({ State::connected }) ? "On. Your AI apps can reach every open SYNOMBIE."
                                      : "On. The button beside your app is the next step.";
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
    if (! instanceName.isBeingEdited())
        instanceName.setText (readable (processor.getInstanceName()), juce::dontSendNotification);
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
    for (const auto& r : rows)
    {
        g.setColour (colourOf (r.shown.tone));
        const auto line = r.state.getBounds();
        g.fillEllipse (
            juce::Rectangle<int> (line.getX() - dotSize - dotGap, line.getCentreY() - dotSize / 2, dotSize, dotSize)
                .toFloat());
    }
}

void McpPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    toggleButton.setBounds (area.removeFromTop (row).removeFromRight (buttonWidth)); // the title is left of it

    for (auto& r : rows)
    {
        area.removeFromTop (gap);
        auto line = area.removeFromTop (appRow);
        r.name.setBounds (line.removeFromLeft (nameWidth));
        r.first.setBounds (line.removeFromRight (buttonWidth).withSizeKeepingCentre (buttonWidth, row));
        line.removeFromRight (gap);
        r.second.setBounds (line.removeFromRight (buttonWidth).withSizeKeepingCentre (buttonWidth, row));
        r.state.setBounds (line.withTrimmedLeft (dotSize + dotGap));
    }

    area.removeFromTop (gap);
    auto called = area.removeFromTop (row);
    instanceLabel.setBounds (called.removeFromLeft (calledWidth));
    instanceName.setBounds (called);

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
