// Saving the sound that is heard now, whoever made it (RDD LIB-09): by hand, by an agent or by the chat.
#include "fakes/ScriptedModel.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/ResultSaver.h"
#include "synombie/engine/SynthProcessor.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <string>

using namespace synombie;
using namespace std::chrono_literals;
using Json = nlohmann::json;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
struct Synth
{
    Synth() = default;
    ~Synth()
    {
        chat.reset();
        disk.reset();
        parent.deleteRecursively();
    }
    JUCE_DECLARE_NON_COPYABLE (Synth)

    template<typename Ready>
    static void waitFor (Ready&& ready)
    {
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (! ready() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE (ready());
    }

    engine::SavedResult save (const juce::String& name, const juce::StringArray& tags = {})
    {
        std::optional<engine::SavedResult> saved;
        chat->saveSound ({ name, tags }, [&saved] (const engine::SavedResult& s) { saved = s; });
        waitFor ([&saved] { return saved.has_value(); });
        return *saved;
    }

    void turn (const juce::String& prompt)
    {
        REQUIRE (chat->send ("ollama", "http://localhost:11434/v1", "test-model", prompt, {}));
        waitFor ([this] { return ! chat->isBusy(); });
    }

    /** As the user or the DAW turns it. */
    void turnCutoff (float hz)
    {
        auto& cutoff = *processor.getState().getParameter (engine::params::idFor ("filter.cutoff_hz").getParamID());
        cutoff.setValueNotifyingHost (cutoff.convertTo0to1 (hz));
    }

    static Json infoOf (const juce::File& folder)
    {
        return Json::parse (folder.getChildFile ("info.json").loadFileAsString().toStdString());
    }

    juce::File parent = juce::File::createTempFile ("save");
    storage::PresetLibrary library { parent.getChildFile ("Library") };
    engine::SynthProcessor processor;
    engine::PatchBinding& binding = processor.getPatchBinding();
    std::shared_ptr<storage::IoWorker> disk = std::make_shared<storage::IoWorker>();
    std::unique_ptr<engine::ChatWorker> chat = std::make_unique<engine::ChatWorker> (
        binding,
        std::make_unique<test::ScriptedModel> (
            [] (const Results& results, int)
            {
                if (! results.empty())
                    return Says { "Done." };
                const Json change { { "id", "filter.cutoff_hz" }, { "value", 400.0 } };
                return Says { "", { { "set_params", { { "changes", Json::array ({ change }) } } } } };
            }),
        library, std::make_shared<storage::UserSettings>(), nullptr, disk);
};
} // namespace

TEST_CASE ("a sound made by hand is saved as it is heard (LIB-09)", "[save][engine]")
{
    Synth s;
    REQUIRE (s.chat->setOn (GENERATE (true, false)));
    REQUIRE (s.binding.addModulation ("lfo1", "filter.cutoff_hz", 0.3).ok());
    s.turnCutoff (620.0f);
    const auto step = s.binding.patch().newestStep();

    const auto saved = s.save ("Dark Reese", { "bass", "dark" });
    CHECK (saved.error.empty());
    CHECK (saved.name == "Dark Reese");
    CHECK (s.binding.patch().newestStep() == step); // saving is no edit
    CHECK (s.binding.patch().state().meta.value ("name", "") == "Init");

    const auto loaded = s.library.load ("Dark Reese");
    REQUIRE (loaded.ok());
    CHECK (loaded.state.values == s.binding.patch().state().values);
    CHECK (loaded.state.mods == s.binding.patch().state().mods);
    CHECK (loaded.state.mods.size() == 1);
    CHECK (s.library.list().at (0).tags == std::vector<std::string> { "bass", "dark" });

    const auto info = Synth::infoOf (saved.folder);
    CHECK (info.contains ("created"));
    CHECK (info["measurements"].contains ("centroid_hz"));
    CHECK (info["parent"].is_null());
    for (const auto* field : { "prompt", "provider", "model", "taste" })
        CHECK_FALSE (info.contains (field));
    CHECK (saved.folder.getChildFile ("preview.ogg").getSize() > 0);
}

TEST_CASE ("a taken name is refused with a free one, and nothing is replaced (LIB-09)", "[save][engine]")
{
    Synth s;
    const auto name = GENERATE (juce::String ("Dark Reese"), juce::String::repeatedString ("a", 64));
    s.turnCutoff (620.0f);
    REQUIRE (s.save (name).error.empty());
    const auto first = s.binding.patch().state().values;
    s.turnCutoff (5000.0f);

    const auto again = s.save (name.toLowerCase());
    CHECK (again.error == "There is a sound named \"" + name.toLowerCase().toStdString() + "\" already.");
    CHECK (again.freeName.ends_with (" 2"));
    CHECK (engine::isPresetName (juce::String (again.freeName)));
    REQUIRE (s.library.list().size() == 1);
    CHECK (s.library.load (name.toStdString()).state.values == first);
    CHECK (s.save (juce::String (again.freeName)).error.empty());
}

TEST_CASE ("names and tags that will not do are told in words (LIB-09)", "[save][engine]")
{
    Synth s;
    for (const auto& name :
         { juce::String(), juce::String ("   "), juce::String::repeatedString ("a", 65), juce::String ("a\nb") })
        CHECK (s.save (name).error == "Give it a name of 1 to 64 characters.");
    CHECK (s.save ("Nine", { "1", "2", "3", "4", "5", "6", "7", "8", "9" }).error == "Use up to 8 tags.");
    CHECK (s.library.list().empty());

    for (const auto* name : { "Bass/Lead",
                              "\xc3\x89"
                              "cho \xf0\x9f\x8e\x9b" })
    {
        CHECK (s.save ("  " + juce::String::fromUTF8 (name) + " ").error.empty());
        CHECK (s.library.load (name).ok());
        CHECK (s.library.load (name).state.meta.value ("name", "") == name);
    }
    CHECK (engine::tagsIn (" bass, dark,, bass ") == juce::StringArray { "bass", "dark" });
    CHECK (engine::tagsIn ({}).isEmpty());
}

TEST_CASE ("a sound of the chat is saved with its prompt, and still waits for the user (LIB-09)", "[save][engine]")
{
    Synth s;
    s.turn ("dark bass");
    REQUIRE (s.save ("").error == "Give it a name of 1 to 64 characters."); // and can be saved after that
    const auto saved = s.save ("Mine");
    REQUIRE (saved.error.empty());
    const auto info = Synth::infoOf (saved.folder);
    CHECK (info["prompt"] == "dark bass");
    CHECK (info["model"] == "test-model");
    CHECK (info.contains ("taste"));
    CHECK (s.chat->isUndecided());
    CHECK (s.library.list().at (0).tags.empty()); // as typed
    CHECK (s.chat->getHistory().entries().at (0).savedAs == "Mine");

    // Changed by hand since, and saved again: as it is heard now.
    s.turnCutoff (3000.0f);
    REQUIRE (s.save ("Mine too").error.empty());
    CHECK (s.library.load ("Mine too").state.values == s.binding.patch().state().values);
    CHECK (s.library.load ("Mine").state.values != s.binding.patch().state().values);
    CHECK (s.chat->getHistory().entries().at (0).savedAs == "Mine");
}

TEST_CASE ("closing the synth during a save finishes it (LIB-09)", "[save][engine]")
{
    Synth s;
    bool told = false;
    s.chat->saveSound ({ "Last one", {} }, [&told] (const engine::SavedResult&) { told = true; });
    s.disk.reset();
    s.chat.reset(); // waits for its disk worker
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK_FALSE (told);
    CHECK (s.library.load ("Last one").ok());
}
