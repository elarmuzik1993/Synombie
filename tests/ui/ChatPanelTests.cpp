// The chat panel (RDD CHT-01, PAT-04, PAT-05) on a real instance with a scripted model, no window and
// no network: a turn from prompt to decision, cancelling, and an editor closed on the way.
#include "fakes/FakeHttpClient.h"
#include "fakes/FakeKeyStore.h"
#include "fakes/FakeTrash.h"
#include "fakes/ScriptedModel.h"
#include "synombie/engine/Parameters.h"
#include "synombie/ui/ChatPanel.h"
#include "synombie/ui/HistoryButton.h"
#include "synombie/ui/LibraryButton.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <utility>
#include <vector>

using namespace synombie;
using namespace std::chrono_literals;
using Catch::Matchers::ContainsSubstring;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
Says closesTheFilter (const Results& results, int)
{
    if (! results.empty())
        return { "Darker now." };
    return { "", { { "set_params", { { "changes", { { { "id", "filter.cutoff_hz" }, { "value", 900 } } } } } } } };
}

template<typename T>
T& child (juce::Component& parent, const char* id)
{
    auto* c = dynamic_cast<T*> (parent.findChildWithID (id));
    REQUIRE (c != nullptr);
    return *c;
}

/** An instance, a chat on it whose provider is the test's, and the panel, set to Ollama: no key. */
struct Fixture
{
    explicit Fixture (std::unique_ptr<agent::IHttpClient> client)
        : chat (processor.getPatchBinding(), std::move (client))
    {
        open();
        child<juce::ComboBox> (*panel, "provider").setSelectedItemIndex (1, juce::sendNotificationSync);
    }

    void open()
    {
        panel = std::make_unique<ui::ChatPanel> (chat);
        panel->setSize (ui::ChatPanel::preferredWidth, ui::ChatPanel::preferredHeight);
    }

    void click (const char* id) { child<juce::TextButton> (*panel, id).onClick(); }
    void clickDiff (const char* id) { child<juce::TextButton> (diff(), id).onClick(); }
    juce::Component& diff() { return child<juce::Component> (*panel, "diff"); }
    bool shows (const char* id) { return child<juce::Component> (*panel, id).isVisible(); }

    std::string text (const char* id) { return child<juce::TextEditor> (*panel, id).getText().toStdString(); }
    std::string status() { return child<juce::Label> (*panel, "status").getText().toStdString(); }

    void send (const char* message)
    {
        child<juce::TextEditor> (*panel, "prompt").setText (message, false);
        click ("send");
    }

    void waitForTurn()
    {
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (chat.isBusy() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE_FALSE (chat.isBusy());
        if (panel != nullptr)
            panel->refresh();
    }

    double cutoff() { return processor.getPatchBinding().patch().state().value ("filter.cutoff_hz"); }

    engine::SynthProcessor processor;
    engine::ChatWorker chat;
    std::unique_ptr<ui::ChatPanel> panel;
};

void checkNothingOverlaps (const juce::Component& panel)
{
    std::vector<juce::Component*> shown;
    for (auto* c : panel.getChildren())
        if (c->isVisible())
            shown.push_back (c);
    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        INFO (shown[i]->getComponentID().toStdString());
        CHECK_FALSE (shown[i]->getBounds().isEmpty());
        CHECK (panel.getLocalBounds().contains (shown[i]->getBounds()));
        for (std::size_t j = i + 1; j < shown.size(); ++j)
            CHECK_FALSE (shown[i]->getBounds().intersects (shown[j]->getBounds()));
    }
}
} // namespace

TEST_CASE ("the chat panel offers every preset and fills in its URL and model", "[ui][chat]")
{
    engine::SynthProcessor p;
    ui::ChatPanel panel (p.getChat());

    auto& provider = child<juce::ComboBox> (panel, "provider");
    REQUIRE (provider.getNumItems() == 4);
    CHECK (provider.getText() == "OpenRouter");
    CHECK (child<juce::TextEditor> (panel, "baseUrl").getText() == "https://openrouter.ai/api/v1");
    CHECK_THAT (child<juce::Label> (panel, "key").getText().toStdString(), ContainsSubstring ("OPENROUTER_API_KEY"));

    provider.setSelectedItemIndex (1, juce::sendNotificationSync);
    CHECK (child<juce::TextEditor> (panel, "baseUrl").getText() == "http://localhost:11434/v1");
    CHECK (child<juce::TextEditor> (panel, "model").getText() == "qwen2.5:14b");
    CHECK (child<juce::Label> (panel, "key").getText() == "No key needed");
}

TEST_CASE ("a prompt changes the sound and shows its reply and its changes to decide", "[ui][chat]")
{
    Fixture f (std::make_unique<test::ScriptedModel> (closesTheFilter));
    CHECK_FALSE (f.shows ("diff"));

    f.send ("darker");
    CHECK (f.text ("prompt").empty());
    CHECK (f.shows ("cancel"));
    CHECK_FALSE (f.shows ("send"));
    CHECK_THAT (f.text ("transcript"), ContainsSubstring ("You: darker")); // while it runs

    f.waitForTurn();
    CHECK (f.shows ("send"));
    CHECK_FALSE (f.shows ("cancel"));
    CHECK_THAT (f.text ("transcript"), ContainsSubstring ("Darker now."));
    REQUIRE (f.shows ("diff"));
    CHECK_FALSE (f.shows ("undo"));
    CHECK (child<juce::TextEditor> (f.diff(), "changes").getText()
           == juce::String::fromUTF8 ("Filter Cutoff: 8.00 kHz \xe2\x86\x92 900 Hz"));
    CHECK (f.cutoff() == Catch::Approx (900.0));

    SECTION ("accept keeps it")
    {
        f.clickDiff ("accept");
        CHECK (f.cutoff() == Catch::Approx (900.0));
        CHECK_THAT (f.text ("transcript"), ContainsSubstring ("[Accepted]"));

        REQUIRE (f.shows ("undo"));
        f.click ("undo");
        CHECK (f.cutoff() == Catch::Approx (8000.0));
        CHECK_THAT (f.text ("transcript"), ContainsSubstring ("[Undone]"));
    }
    SECTION ("reject puts the sound back")
    {
        f.clickDiff ("reject");
        CHECK (f.cutoff() == Catch::Approx (8000.0));
        CHECK_THAT (f.text ("transcript"), ContainsSubstring ("[Rejected]"));
    }
    SECTION ("a new chat accepts it and starts empty")
    {
        f.click ("newChat");
        CHECK (f.cutoff() == Catch::Approx (900.0));
        CHECK (f.text ("transcript").empty());
    }
    CHECK_FALSE (f.shows ("diff"));
    CHECK_FALSE (f.shows ("undo"));
    CHECK (f.status().empty());
}

TEST_CASE ("Like and Dislike rate the sound that plays (SND-04)", "[ui][chat][taste]")
{
    using Rating = engine::History::Rating;
    Fixture f (std::make_unique<test::ScriptedModel> (closesTheFilter));
    CHECK_FALSE (f.shows ("like"));
    f.send ("darker");
    f.waitForTurn();
    const auto rating = [&f] { return f.chat.getHistory().entries().at (0).rating; };
    REQUIRE (f.shows ("like"));
    CHECK_FALSE (f.shows ("note"));

    f.click ("like");
    CHECK (rating() == Rating::up);
    CHECK (child<juce::TextButton> (*f.panel, "like").getToggleState());
    CHECK (f.shows ("note"));
    f.click ("dislike");
    CHECK (rating() == Rating::down);
    CHECK_FALSE (child<juce::TextButton> (*f.panel, "like").getToggleState());
    f.click ("dislike"); // again: taken back
    CHECK (rating() == Rating::none);

    f.clickDiff ("reject");
    CHECK_FALSE (f.shows ("like")); // that sound is gone
}

TEST_CASE ("the card drops a change once the user moves that knob (PAT-06)", "[ui][chat]")
{
    Fixture f (std::make_unique<test::ScriptedModel> (
        [] (const Results& results, int) -> Says
        {
            if (! results.empty())
                return { "Done." };
            return { "",
                     { { "set_params",
                         { { "changes",
                             { { { "id", "filter.cutoff_hz" }, { "value", 900 } },
                               { { "id", "fx.drive" }, { "value", 0.5 } } } } } } } };
        }));
    f.send ("darker and dirtier");
    f.waitForTurn();
    auto& changes = child<juce::TextEditor> (f.diff(), "changes");
    CHECK (changes.getText().contains ("Filter Cutoff"));

    auto& cutoff = *f.processor.getState().getParameter (engine::params::idFor ("filter.cutoff_hz").getParamID());
    cutoff.setValueNotifyingHost (cutoff.convertTo0to1 (2000.0f));
    f.processor.getPatchBinding().pullFromHost(); // its timer's work
    f.panel->refresh();
    CHECK_FALSE (changes.getText().contains ("Filter Cutoff"));
    CHECK (changes.getText().contains ("Drive: "));

    f.clickDiff ("reject");
    CHECK (f.cutoff() == Catch::Approx (2000.0).epsilon (0.001)); // the user's own stays
}

TEST_CASE ("Cancel ends the turn, and what was typed meanwhile stays", "[ui][chat]")
{
    Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse {}, 30s));
    f.send ("darker");
    f.send ("and wider"); // refused while the turn runs

    f.click ("cancel");
    CHECK (f.status() == "Cancelling...");
    f.waitForTurn();
    CHECK_THAT (f.text ("transcript"), ContainsSubstring ("Cancelled."));
    CHECK (f.text ("prompt") == "and wider");
    CHECK (f.shows ("send"));
    CHECK_FALSE (f.shows ("diff"));
}

TEST_CASE ("closing the editor during a turn loses nothing", "[ui][chat]")
{
    Fixture f (std::make_unique<test::ScriptedModel> (closesTheFilter));
    child<juce::TextEditor> (*f.panel, "model").setText ("my-model", false);
    f.send ("darker");
    f.panel.reset();
    f.waitForTurn();

    f.open();
    CHECK (f.text ("model") == "my-model");
    CHECK (child<juce::ComboBox> (*f.panel, "provider").getText() == "Ollama (local)");
    CHECK_THAT (f.text ("transcript"), ContainsSubstring ("Darker now."));
    REQUIRE (f.shows ("diff"));
    f.clickDiff ("reject");
    CHECK (f.cutoff() == Catch::Approx (8000.0));
}

TEST_CASE ("the History button lists the results, newest first, and loads the one clicked (LIB-02)",
           "[ui][chat][history]")
{
    Fixture f (std::make_unique<test::ScriptedModel> (closesTheFilter));
    ui::HistoryButton button (f.chat);
    const auto items = [&button]
    {
        std::vector<juce::PopupMenu::Item> found;
        const auto menu = button.menu();
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
            if (! i.getItem().isSeparator)
                found.push_back (i.getItem());
        return found;
    };
    CHECK_FALSE (button.isEnabled());

    f.send ("darker");
    button.refresh();
    CHECK_FALSE (button.isEnabled()); // while it runs
    f.waitForTurn();
    f.clickDiff ("reject");
    f.send ("darker\nagain");
    f.waitForTurn();
    f.clickDiff ("reject");
    button.refresh();
    CHECK (button.isEnabled());

    auto shown = items();
    REQUIRE (shown.size() == 3);
    CHECK (shown[2].text == "Save to library");
    REQUIRE (shown[2].subMenu != nullptr);
    CHECK (shown[2].subMenu->getNumItems() == 2);
    CHECK (shown[0].text.contains ("again"));
    CHECK (shown[1].text.endsWith ("darker  (rejected)"));

    shown[1].action();
    CHECK (f.cutoff() == Catch::Approx (900.0));
    shown = items();
    REQUIRE (shown.size() == 4);
    CHECK (shown[0].text.startsWith ("Undo"));
    shown[0].action();
    CHECK (f.cutoff() == Catch::Approx (8000.0));
}

TEST_CASE ("the Library button lists the saved presets, or says there are none (LIB-04)", "[ui][chat][storage]")
{
    engine::SynthProcessor p;
    ui::LibraryButton button (p.getChat());
    const auto items = [&button] (const engine::ChatWorker::Presets& presets)
    {
        std::vector<juce::PopupMenu::Item> found;
        const auto menu = button.menu (presets);
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
            found.push_back (i.getItem());
        return found;
    };
    const auto none = items ({});
    REQUIRE (none.size() == 1);
    CHECK_FALSE (none[0].isEnabled);

    const auto some = items ({ { "Dark reese", { "bass", "dark" }, {} }, { "Pad", {}, {} } });
    REQUIRE (some.size() == 4);
    CHECK (some[0].text == "Dark reese  (bass, dark)");
    CHECK (some[1].text == "Pad");
    CHECK (some[2].isSeparator);
    CHECK (some[3].text == "Delete a sound");
    REQUIRE (some[3].subMenu != nullptr);
    CHECK (some[3].subMenu->getNumItems() == 2);

    juce::String told;
    button.onMessage = [&told] (const juce::String& message) { told = message; };
    some[1].action(); // its folder does not exist
    const auto until = std::chrono::steady_clock::now() + 20s;
    while (told.isEmpty() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    CHECK (told.startsWith ("Not loaded."));
}

TEST_CASE ("a sound is deleted from the Library menu once the user says so (LIB-10)", "[ui][storage][delete]")
{
    const auto parent = juce::File::createTempFile ("delete");
    const auto trash = std::make_shared<test::FakeTrash> (parent.getChildFile ("Bin"));
    const storage::PresetLibrary library (parent.getChildFile ("Library"), trash);
    for (const auto* name : { "Ice", "Pad" })
    {
        auto state = patch::Patch().state();
        state.meta = { { "name", name } };
        REQUIRE (library.save (state, nlohmann::json::object()).error.empty());
    }

    engine::SynthProcessor processor;
    const auto disk = std::make_shared<storage::IoWorker>();
    engine::ChatWorker chat (processor.getPatchBinding(), std::make_unique<test::ScriptedModel> (closesTheFilter),
                             library, std::make_shared<storage::UserSettings>(), nullptr, disk);
    auto button = std::make_unique<ui::LibraryButton> (chat);
    juce::String told;
    button->onMessage = [&told] (const juce::String& message) { told = message; };
    juce::MessageBoxOptions asked;
    std::function<void (int)> answer;
    button->ask = [&] (const juce::MessageBoxOptions& options, std::function<void (int)> onAnswer)
    {
        asked = options;
        answer = std::move (onAnswer);
    };

    const auto chooseFirst = [&]
    {
        const auto menu = button->menu (library.list());
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
            if (i.getItem().text == "Delete a sound")
            {
                juce::PopupMenu::MenuItemIterator sounds (*i.getItem().subMenu);
                REQUIRE (sounds.next());
                sounds.getItem().action();
                return;
            }
        FAIL ("no Delete a sound");
    };
    const auto settle = [&disk]
    {
        std::promise<void> written;
        disk->post ([&written] { written.set_value(); });
        written.get_future().wait();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    };
    const juce::String bin (storage::trashName);

    chooseFirst();
    CHECK (asked.getTitle() == "Delete \"Ice\"?");
    CHECK (asked.getMessage() == "It goes to the " + bin + ", and you can put it back from there.");
    REQUIRE (asked.getButtons().size() == 2);
    CHECK (asked.getButtons()[0].getText() == "Cancel");
    CHECK (asked.getButtons()[1].getText() == "Delete");
    answer (0);
    settle();
    CHECK (library.list().size() == 2);
    CHECK (told.isEmpty());

    chooseFirst();
    answer (1);
    settle();
    CHECK (told == "\"Ice\" is in the " + bin + ".");
    CHECK (library.list().size() == 1);

    trash->answer = storage::ITrash::Moved::failed;
    chooseFirst();
    answer (1);
    settle();
    CHECK (told == "Not deleted. The system could not move it to the " + bin + ".");
    CHECK (library.list().size() == 1);

    trash->answer = storage::ITrash::Moved::yes;
    processor.renameSound ("Pad"); // the one that plays
    chooseFirst();
    answer (1);
    settle();
    CHECK (told == "\"Pad\" is in the " + bin + ". It still plays here.");
    CHECK (processor.getSoundName() == "Pad");
    CHECK (library.list().empty());

    REQUIRE (library.save (processor.getPatchBinding().patch().state(), nlohmann::json::object()).error.empty());
    chooseFirst();
    button.reset(); // the window is closed while it asks
    answer (1);
    settle();
    CHECK (library.list().size() == 1);
    parent.deleteRecursively();
}

TEST_CASE ("the chat says which sounds the AI was told of, and the Library button offers to forget them (SND-05)",
           "[ui][chat][taste]")
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("synombie-taste-" + juce::Uuid().toString());
    const storage::PresetLibrary library (folder);
    patch::Patch liked;
    auto state = liked.state();
    state.meta = { { "name", "Good bass" } };
    const auto now = juce::Time::getCurrentTime().toISO8601 (true).toStdString();
    REQUIRE (library.save (state, { { "taste", { { "liked", true }, { "at", now } } } }).error.empty());

    engine::SynthProcessor processor;
    engine::ChatWorker chat (processor.getPatchBinding(), std::make_unique<test::ScriptedModel> (closesTheFilter),
                             library, std::make_shared<storage::UserSettings>(), nullptr,
                             std::make_shared<storage::IoWorker>(),
                             std::make_shared<const storage::TasteMemory> (folder, folder.getChildFile ("Logs")));
    REQUIRE (chat.send ("ollama", "http://localhost:11434/v1", "test-model", "a bass", {}));
    const auto until = std::chrono::steady_clock::now() + 20s;
    while (chat.isBusy() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    REQUIRE_FALSE (chat.isBusy());

    ui::ChatPanel panel (chat);
    panel.refresh();
    CHECK_THAT (child<juce::TextEditor> (panel, "transcript").getText().toStdString(),
                ContainsSubstring ("[Told the AI you like: Good bass]") && ! ContainsSubstring ("disliked"));

    ui::LibraryButton button (chat);
    juce::String last;
    const auto menu = button.menu ({});
    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
        last = i.getItem().text;
    CHECK (last == "Forget my taste...");
    folder.deleteRecursively();
}

TEST_CASE ("an empty message is not sent, and a failure is told in the conversation", "[ui][chat]")
{
    Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse { 0, {} }));
    f.send ("  ");
    CHECK (f.status() == "Type a message first.");
    CHECK (f.chat.turns().empty());

    f.send ("darker");
    f.waitForTurn();
    CHECK_THAT (f.text ("transcript"), ContainsSubstring ("Could not reach"));
    CHECK_FALSE (f.shows ("diff"));
}

TEST_CASE ("the chat is a column beside the knobs and the routes", "[ui][chat]")
{
    const auto settings = std::make_shared<storage::UserSettings>();
    REQUIRE (settings->setChatOn (true));
    engine::SynthProcessor p (settings);
    ui::SynthEditor editor (p);
    const auto& panel = editor.getChatArea(); // the chat fills it
    const auto knobs = editor.getKnobPage().getBounds(), routes = editor.getModulationPanel().getBounds();
    CHECK (editor.getChatPanel().getBounds() == panel.getLocalBounds());

    CHECK (panel.getWidth() == ui::ChatPanel::preferredWidth);
    CHECK (panel.getHeight() >= ui::ChatPanel::preferredHeight);
    CHECK (panel.getY() == knobs.getY());
    CHECK (panel.getBottom() == routes.getBottom());
    CHECK (panel.getX() >= knobs.getRight());
    CHECK (panel.getX() >= routes.getRight());
    CHECK (editor.getContent().getLocalBounds().contains (panel.getBounds()));
}

TEST_CASE ("the provider folds away, and the chat says which one it is", "[ui][chat]")
{
    Fixture f (std::make_unique<test::ScriptedModel> (closesTheFilter));
    auto& connection = child<juce::TextButton> (*f.panel, "connection");
    child<juce::TextEditor> (*f.panel, "model").setText ("some-model");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20); // the editor tells of it later
    CHECK_THAT (connection.getButtonText().toStdString(), ContainsSubstring ("some-model"));

    const auto open = connection.getToggleState();
    f.click ("connection");
    CHECK (f.shows ("model") != open);
    f.click ("connection");
    CHECK (f.shows ("model") == open);
    f.send ("darker");
    f.waitForTurn();
    CHECK_FALSE (f.shows ("baseUrl")); // room for the answer

    // Everything that shows has its own place while the changes wait, with the provider folded and open.
    REQUIRE (f.shows ("diff"));
    CHECK (f.shows ("darker"));
    checkNothingOverlaps (*f.panel);
    f.click ("connection");
    CHECK_FALSE (f.shows ("darker"));
    checkNothingOverlaps (*f.panel);
}

TEST_CASE ("a key is pasted once, then replaced or removed, and never shown again (NFR-06)", "[ui][chat][keys]")
{
    const std::string secret = "made-up-pasted-key"; // made up: allow-secret
    const auto kept = std::make_shared<test::FakeKeyStore::State>();
    const auto ring = std::make_shared<engine::KeyRing> (std::make_unique<test::FakeKeyStore> (kept),
                                                         [] (const std::string&) { return std::string(); });
    engine::SynthProcessor processor;
    engine::ChatWorker chat (processor.getPatchBinding(), std::make_unique<test::ScriptedModel> (closesTheFilter),
                             storage::PresetLibrary (juce::File::createTempFile ("never-written")),
                             std::make_shared<storage::UserSettings>(), nullptr, std::make_shared<storage::IoWorker>(),
                             nullptr, ring);
    ui::ChatPanel panel (chat), other (chat); // as in two windows
    for (auto* p : { &panel, &other })
        p->setSize (ui::ChatPanel::preferredWidth, ui::ChatPanel::preferredHeight);
    const auto shows = [&panel] (const char* id) { return child<juce::Component> (panel, id).isVisible(); };
    const auto click = [&panel] (const char* id) { child<juce::TextButton> (panel, id).onClick(); };
    auto& field = child<juce::TextEditor> (panel, "newKey");
    const auto label = [] (ui::ChatPanel& p, const char* id) { return child<juce::Label> (p, id).getText(); };
    const auto until = [&] (const std::function<bool()>& done)
    {
        const auto end = std::chrono::steady_clock::now() + 20s;
        while (! done() && std::chrono::steady_clock::now() < end)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            panel.refresh();
            other.refresh();
        }
        REQUIRE (done());
    };
    // No part of the panel holds the key, for the eye, a tooltip or a screen reader.
    const auto isHidden = [&]
    {
        for (auto* p : { &panel, &other })
            for (auto* c : p->getChildren())
            {
                INFO (c->getComponentID().toStdString());
                auto all = c->getName() + c->getTitle() + c->getDescription() + c->getHelpText();
                if (auto* tip = dynamic_cast<juce::TooltipClient*> (c))
                    all << tip->getTooltip();
                if (auto* text = dynamic_cast<juce::TextEditor*> (c))
                    all << text->getText();
                if (auto* text = dynamic_cast<juce::Label*> (c))
                    all << text->getText();
                if (auto* button = dynamic_cast<juce::Button*> (c))
                    all << button->getButtonText();
                CHECK_FALSE (all.contains (juce::String (secret)));
            }
    };

    until ([&] { return shows ("newKey"); }); // a key is missing: the panel opens by itself
    CHECK (field.getPasswordCharacter() != 0);
    CHECK (shows ("saveKey"));
    CHECK_FALSE (shows ("keepKey"));
    CHECK_FALSE (shows ("removeKey"));
    CHECK (label (panel, "keyHint") == "Kept in the test's memory.");
    checkNothingOverlaps (panel);

    click ("saveKey"); // nothing pasted
    CHECK (label (panel, "keyHint").contains ("Paste the API key first"));

    field.setText (secret, false);
    click ("saveKey");
    CHECK (field.isEmpty());
    CHECK_FALSE (field.undo()); // nor does undo bring it back
    CHECK (field.isEmpty());
    // A quick store has saved it before the click returns, and the other window hears of it at its next refresh.
    until ([&] { return shows ("replaceKey") && label (other, "key") == "Key saved"; });
    CHECK (kept->keys["openrouter"] == secret);
    CHECK (label (panel, "key") == "Key saved");
    CHECK_FALSE (shows ("newKey"));
    checkNothingOverlaps (panel);
    isHidden();

    SECTION ("replace, and keep after all")
    {
        click ("replaceKey");
        CHECK (shows ("newKey"));
        checkNothingOverlaps (panel);
        field.setText ("not sure", false);
        click ("keepKey");
        CHECK (field.isEmpty());
        CHECK (shows ("replaceKey"));

        click ("replaceKey");
        field.setText ("another", false);
        click ("saveKey");
        until ([&] { return shows ("replaceKey"); });
        CHECK (kept->keys["openrouter"] == "another");
    }
    SECTION ("a refusal is said, and the field stays")
    {
        kept->problem = "Another program saved it.";
        click ("replaceKey");
        field.setText ("another", false);
        click ("saveKey");
        until ([&] { return label (panel, "keyHint") == "Another program saved it."; });
        CHECK (shows ("newKey"));
        CHECK (kept->keys["openrouter"] == secret);
    }
    // The only test that opens a window, which JUCE on Linux cannot survive without a display: CI gives it one.
    const bool hasDisplay = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr;
    if (hasDisplay)
    {
        SECTION ("removed once the user confirms")
        {
            for (const auto answer : { 0, 1 })
            {
                click ("removeKey");
                auto* window = dynamic_cast<juce::AlertWindow*> (juce::Component::getCurrentlyModalComponent());
                REQUIRE (window != nullptr);
                window->exitModalState (answer);
                if (answer == 0)
                {
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                    CHECK (shows ("removeKey"));
                    CHECK (kept->keys.contains ("openrouter"));
                }
            }
            until ([&] { return shows ("newKey"); });
            CHECK_FALSE (kept->keys.contains ("openrouter"));
        }
    }
    SECTION ("what is typed for one provider never goes to another")
    {
        click ("replaceKey");
        field.setText (secret, false);
        child<juce::ComboBox> (panel, "provider").setSelectedItemIndex (2, juce::sendNotificationSync);
        CHECK (field.isEmpty());
        until ([&] { return shows ("newKey"); }); // this one has no key
        CHECK_FALSE (kept->keys.contains ("claude"));

        child<juce::ComboBox> (panel, "provider").setSelectedItemIndex (1, juce::sendNotificationSync);
        CHECK (label (panel, "key") == "No key needed");
        CHECK_FALSE (shows ("keyHint"));
    }
    SECTION ("a turn uses it, and there is room while its changes wait")
    {
        child<juce::TextEditor> (panel, "prompt").setText ("darker", false);
        click ("send");
        until ([&] { return ! chat.isBusy() && shows ("diff"); });
        click ("connection");
        CHECK (shows ("replaceKey"));
        CHECK_FALSE (shows ("keyHint"));
        checkNothingOverlaps (panel);
        kept->problem = "Another program saved it.";
        click ("replaceKey");
        field.setText ("another", false);
        click ("saveKey");
        until ([&] { return shows ("keyHint"); });
        checkNothingOverlaps (panel);
        isHidden();
    }
}

TEST_CASE ("an example fills in the message and sends nothing (UX-02)", "[ui][chat]")
{
    Fixture f (std::make_unique<test::ScriptedModel> (closesTheFilter));
    for (auto [id, words] : { std::pair { "darker", "Darker" }, std::pair { "wider", "Wider" },
                              std::pair { "moreMovement", "More movement" }, std::pair { "punchier", "Punchier" } })
    {
        child<juce::TextEditor> (*f.panel, "prompt").clear();
        f.click (id);
        CHECK (f.text ("prompt") == words);
    }
    CHECK_FALSE (f.chat.isBusy());
    CHECK (f.chat.turns().empty());

    // What was typed stays, and the same example is not written twice.
    child<juce::TextEditor> (*f.panel, "prompt").setText ("A soft pad ", false);
    f.click ("wider");
    f.click ("moreMovement");
    f.click ("wider");
    CHECK (f.text ("prompt") == "A soft pad, wider, more movement");
    CHECK (f.chat.turns().empty());

    f.click ("send");
    f.waitForTurn();
    REQUIRE (f.chat.turns().size() == 1);
    CHECK (f.chat.turns().front().prompt == "A soft pad, wider, more movement");
    CHECK (f.text ("prompt").empty());
}

TEST_CASE ("the switch in the header hides the chat in every editor, and brings it back (CHT-06)", "[ui][chat]")
{
    const auto settings = std::make_shared<storage::UserSettings>();
    settings->setChatView (storage::ChatView::chat); // there is no key
    engine::SynthProcessor p (settings), q (settings);
    ui::SynthEditor editor (p), other (q);
    const auto full = editor.getHeight();
    const auto routes = editor.getModulationPanel().getBounds();
    const auto knobs = editor.getKnobPage().getBounds();
    auto& chatSwitch = child<juce::ToggleButton> (editor.getContent(), "chatSwitch");
    CHECK (chatSwitch.getToggleState());

    chatSwitch.setToggleState (false, juce::sendNotificationSync);
    CHECK_FALSE (p.getChat().isOn());
    CHECK_FALSE (editor.getChatPanel().isVisible());
    CHECK (editor.getHeight() == full); // the cards and the routes take its room
    CHECK (editor.getKnobPage().getWidth() == 1236);
    CHECK (editor.getModulationPanel().getWidth() == 1236);
    CHECK (child<juce::Component> (editor.getContent(), "history").isVisible()); // both work with the chat off
    CHECK (child<juce::Component> (editor.getContent(), "library").isVisible());

    other.followChatSwitch(); // its timer's work
    CHECK_FALSE (other.getChatPanel().isVisible());
    CHECK_FALSE (child<juce::ToggleButton> (other.getContent(), "chatSwitch").getToggleState());
    CHECK_FALSE (ui::SynthEditor (q).getChatPanel().isVisible()); // opened while it is off

    chatSwitch.setToggleState (true, juce::sendNotificationSync);
    CHECK (editor.getChatPanel().isVisible());
    CHECK (editor.getHeight() == full);
    CHECK (editor.getKnobPage().getBounds() == knobs);
    CHECK (editor.getModulationPanel().getBounds() == routes);
}

TEST_CASE ("the card names what changed as the knobs do", "[ui][names]")
{
    using Kind = patch::Change::Kind;
    ui::DiffCard card;
    const std::vector<patch::Change> changes {
        { Kind::param, "filter.type", "lp24", "bp12" },
        { Kind::param, "osc2.enabled", false, true },
        { Kind::param, "osc1.unison_voices", 1, 5 },
        { Kind::mod, "lfo1->osc1.wt_pos", nullptr, 0.3 },
        { Kind::mod, "modwheel->fx.drive", 0.5, nullptr },
        { Kind::wavetable, "osc1", nullptr, "a script" },
        { Kind::lfo, "lfo2", nullptr, nlohmann::json::array ({ 1 }) },
    };
    card.show (changes);
    CHECK (child<juce::TextEditor> (card, "changes").getText()
           == juce::String::fromUTF8 ("Filter Type: Low-pass 24 dB \xe2\x86\x92 Band-pass 12 dB\n"
                                      "Osc 2 On: off \xe2\x86\x92 on\n"
                                      "Osc 1 Unison: 1 \xe2\x86\x92 5\n"
                                      "LFO 1 \xe2\x86\x92 Osc 1 Position: none \xe2\x86\x92 0.30\n"
                                      "Mod wheel \xe2\x86\x92 Drive: 0.50 \xe2\x86\x92 none\n"
                                      "Osc 1 wavetable script set\n"
                                      "LFO 2 shape drawn"));
}
