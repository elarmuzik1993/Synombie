#pragma once

// What the tests of the Connect panel and of the chat's place share: an instance whose hub has a fake runner and a
// port of its own, so that no test touches the user's apps or a SYNOMBIE that is open.
#include "fakes/FakeCommandRunner.h"
#include "synombie/engine/McpHub.h"
#include "synombie/ui/AgentRows.h"
#include "synombie/ui/Look.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <vector>

namespace synombie::test
{

/** A port that is free now: these tests run side by side, and a DAW may hold the plugin's own. */
inline int freePort()
{
    juce::StreamingSocket socket;
    return socket.createListener (0, "127.0.0.1") ? socket.getBoundPort() : 47850;
}

/** The component with this id in it, however deep. */
inline juce::Component* findIn (juce::Component& parent, const char* id)
{
    if (auto* found = parent.findChildWithID (id))
        return found;
    for (auto* child : parent.getChildren())
        if (auto* found = findIn (*child, id))
            return found;
    return nullptr;
}

/** Runs the message loop until it is so, for 5 s at most. */
inline bool waitUntil (const std::function<bool()>& isSo)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (! isSo() && std::chrono::steady_clock::now() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
    return isSo();
}

/** The user's apps, with a runner that only notes what it is asked. */
struct FakeApps
{
    bool isSettled() const
    {
        using State = engine::AgentApps::Status::State;
        for (const auto app : engine::agentApps)
            if (const auto now = hub->getApps().status (app);
                now.state == State::looking || now.state == State::working || now.signingIn)
                return false;
        return true;
    }

    /** The commands that change an app's settings; the others only ask. */
    std::vector<engine::Command> changes() const
    {
        std::vector<engine::Command> found;
        for (const auto& command : runner->commands())
            if (command[2] == "add" || command[2] == "remove")
                found.push_back (command);
        return found;
    }

    const juce::SharedResourcePointer<ui::SharedLook> look; // texts are measured in the typeface they are drawn in
    const int port = freePort();
    std::shared_ptr<FakeCommandRunner::State> runner = std::make_shared<FakeCommandRunner::State>();
    std::shared_ptr<engine::McpHub> hub = std::make_shared<engine::McpHub> (
        std::make_shared<storage::UserSettings>(), std::make_shared<storage::McpToken>(),
        std::make_shared<engine::AgentApps> (std::make_unique<FakeCommandRunner> (runner)), port);
};

/** What a person sees in it: the rows' parts, not the rows as one. */
inline std::vector<juce::Component*> partsOf (juce::Component& parent)
{
    std::vector<juce::Component*> parts;
    for (auto* child : parent.getChildren())
        if (auto* rows = dynamic_cast<ui::AgentRows*> (child))
            for (auto* part : partsOf (*rows))
                parts.push_back (part);
        else if (child->isVisible())
            parts.push_back (child);
    return parts;
}

/** Nothing in it overlaps or sticks out, and every text has room and speaks plainly. */
inline void checkFits (juce::Component& parent)
{
    std::vector<juce::Rectangle<int>> taken;
    for (auto* part : partsOf (parent))
    {
        INFO (part->getComponentID().toStdString());
        const auto bounds = parent.getLocalArea (part, part->getLocalBounds());
        CHECK_FALSE (bounds.isEmpty());
        CHECK (parent.getLocalBounds().contains (bounds));
        for (const auto& other : taken)
            CHECK_FALSE (bounds.intersects (other));
        taken.push_back (bounds);

        if (const auto* label = dynamic_cast<juce::Label*> (part))
        {
            INFO (label->getText());
            CHECK_FALSE (label->getText().contains ("MCP"));
            CHECK_FALSE (label->getText().contains ("token"));
            const auto room = label->getBorderSize().subtractedFrom (label->getLocalBounds());
            juce::AttributedString text;
            text.append (label->getText(), label->getFont());
            juce::TextLayout laidOut;
            laidOut.createLayout (text, static_cast<float> (room.getWidth()));
            CHECK (laidOut.getHeight() <= static_cast<float> (room.getHeight()));
        }
    }
}

} // namespace synombie::test
