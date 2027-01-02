#pragma once

// What the tests of the chat's place share (CHT-07, MCP-05): an instance whose keys, apps and settings are its own.
#include "fakes/FakeKeyStore.h"
#include "support/ChatOn.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/ChatArea.h"
#include "ui/ConnectFixture.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace synombie::test
{

/** Every provider, as on a computer with no key in its environment. */
inline std::vector<engine::ProviderChoice> choicesWithoutKeys()
{
    auto choices = engine::providerChoices();
    for (auto& c : choices)
        c.keyIsSet = false;
    return choices;
}

inline void click (juce::Component& parent, const char* id)
{
    auto* button = dynamic_cast<juce::Button*> (findIn (parent, id));
    REQUIRE (button != nullptr);
    REQUIRE (button->onClick != nullptr);
    button->onClick();
}

/** An instance with the test's own key store, settings and apps. */
struct Instance : FakeApps
{
    /** `asked` says whether the question of the first opening has been answered (MCP-05). */
    explicit Instance (bool asked = true) { settings->setAskedToConnect (asked); }

    bool settles (ui::ChatArea& area, const std::function<bool()>& isSo)
    {
        return waitUntil (
            [&]
            {
                area.refresh();
                return isSo();
            });
    }

    std::shared_ptr<FakeKeyStore::State> store = std::make_shared<FakeKeyStore::State>();
    std::shared_ptr<engine::KeyRing> keys = std::make_shared<engine::KeyRing> (
        std::make_unique<FakeKeyStore> (store), [] (const std::string&) { return std::string(); });
    std::shared_ptr<storage::UserSettings> settings = settingsWithChat();
    engine::SynthProcessor synth { settings, nullptr, nullptr, keys, hub };
};

} // namespace synombie::test
