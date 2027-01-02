// The chat as the editor will drive it (RDD CHT-02 to CHT-05, PAT-03 to PAT-06): a scripted model
// changes a real instance off the message thread, and the user accepts, rejects, cancels or closes.
#include "fakes/FakeHttpClient.h"
#include "fakes/ScriptedModel.h"
#include "support/ChatOn.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/SynthProcessor.h"

#include <juce_events/juce_events.h>

#include <juce_audio_formats/juce_audio_formats.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <thread>

using namespace synombie;
using namespace std::chrono_literals;
using Catch::Matchers::ContainsSubstring;
using Json = nlohmann::json;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
Says setsCutoff (double hz)
{
    return { "", { { "set_params", { { "changes", { { { "id", "filter.cutoff_hz" }, { "value", hz } } } } } } } };
}

/** Closes the filter to 900 Hz, adds a wobble, listens, then answers with what it measured. */
Says darkerWithWobble (const Results& results, int)
{
    if (results.empty())
    {
        auto says = setsCutoff (900);
        says.calls.push_back (
            { "add_modulation", { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.3 } } });
        return says;
    }
    if (results.back().text.find ("centroid_hz") == std::string::npos)
        return { "", { { "render_and_analyze", { { "note", 48 }, { "hold_s", 0.3 } } } } };
    return { "Darker: " + Json::parse (results.back().text)["centroid_hz"].dump() + " Hz." };
}

/** An instance and a chat on it whose provider is the test's. Presets go nowhere: none are saved. */
struct Fixture
{
    explicit Fixture (std::unique_ptr<agent::IHttpClient> client)
        : chat (std::make_unique<engine::ChatWorker> (processor.getPatchBinding(), std::move (client),
                                                      storage::PresetLibrary (storage::PresetLibrary::defaultFolder()),
                                                      test::settingsWithChat()))
    {
    }

    explicit Fixture (test::ScriptedModel::Brain brain)
        : Fixture (std::make_unique<test::ScriptedModel> (std::move (brain)))
    {
    }

    bool send (const juce::String& prompt)
    {
        reply.reset();
        return chat->send ("ollama", "http://localhost:11434/v1", "test-model", prompt,
                           [this] (const engine::ChatWorker::Reply& r)
                           {
                               CHECK (juce::MessageManager::existsAndIsCurrentThread());
                               reply = r;
                           });
    }

    /** Runs the message loop until the turn's reply is here. */
    const engine::ChatWorker::Reply& waitForReply()
    {
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (! reply && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE (reply.has_value());
        return *reply;
    }

    const engine::ChatWorker::Reply& turn (const juce::String& prompt)
    {
        REQUIRE (send (prompt));
        return waitForReply();
    }

    juce::RangedAudioParameter& knob (std::string_view id)
    {
        return *processor.getState().getParameter (engine::params::idFor (id).getParamID());
    }

    /** What the host sees. */
    double hostCutoff()
    {
        auto& cutoff = knob ("filter.cutoff_hz");
        return static_cast<double> (cutoff.convertFrom0to1 (cutoff.getValue()));
    }

    const patch::Patch& patch() { return processor.getPatchBinding().patch(); }

    engine::SynthProcessor processor;
    std::unique_ptr<engine::ChatWorker> chat;
    std::optional<engine::ChatWorker::Reply> reply;
};
} // namespace

TEST_CASE ("a chat turn changes the instance, and the user accepts or rejects it", "[engine][chat]")
{
    Fixture f (darkerWithWobble);
    const auto start = f.patch().state();

    const auto& reply = f.turn ("darker with a wobble");
    CHECK (reply.ok);
    CHECK_THAT (reply.text.toStdString(), ContainsSubstring ("Darker: ")); // it was really rendered and measured
    CHECK (reply.note.isEmpty());
    REQUIRE (reply.changes.size() == 2);
    CHECK (reply.changes[0].id == "filter.cutoff_hz");
    CHECK (reply.changes[1].id == "lfo1->filter.cutoff_hz");
    CHECK_FALSE (f.chat->isBusy());
    CHECK (f.chat->isUndecided());
    CHECK (f.hostCutoff() == Catch::Approx (900.0).margin (0.1)); // heard before it is decided

    SECTION ("accept is one undo step")
    {
        f.chat->accept();
        CHECK_FALSE (f.chat->isUndecided());
        CHECK (f.hostCutoff() == Catch::Approx (900.0).margin (0.1));
        const auto label = f.processor.getPatchBinding().edit ([] (patch::Patch& p) { return p.undo(); });
        CHECK (label == "darker with a wobble");
        CHECK (f.patch().state() == start);
    }
    SECTION ("reject puts back the patch and the host's knobs, but not one the user moved since (PAT-06)")
    {
        f.knob ("fx.drive").setValueNotifyingHost (0.5f);
        f.chat->reject();
        CHECK_FALSE (f.chat->isUndecided());
        CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));
        CHECK (f.patch().state().mods.empty());
        CHECK (f.patch().state().value ("fx.drive") == Catch::Approx (0.5));
        CHECK_FALSE (f.patch().newestStep().has_value());
    }
}

TEST_CASE ("a turn never blocks the message thread, and one runs at a time (CHT-03)", "[engine][chat]")
{
    const auto body = R"({"choices": [{"message": {"content": "Hello."}, "finish_reason": "stop"}]})";
    Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse { 200, body }, 300ms));

    const auto started = std::chrono::steady_clock::now();
    REQUIRE (f.send ("hi"));
    CHECK (std::chrono::steady_clock::now() - started < 50ms);
    CHECK (f.chat->isBusy());
    CHECK_FALSE (f.chat->send ("ollama", "x", "y", "another", {}));
    CHECK_FALSE (f.chat->startNewChat());

    CHECK (f.waitForReply().text == "Hello.");
    CHECK (f.reply->changes.empty());
    CHECK_FALSE (f.chat->isUndecided()); // it changed nothing: nothing to decide
    CHECK_FALSE (f.patch().inTransaction());
    CHECK_FALSE (f.chat->send ("no such preset", "x", "y", "z", {}));
}

TEST_CASE ("a new prompt accepts the changes still waiting and builds on them (CHT-04)", "[engine][chat]")
{
    double hz = 4000;
    auto model = std::make_unique<test::ScriptedModel> (
        [&hz] (const Results& results, int) { return results.empty() ? setsCutoff (hz) : Says { "Done." }; });
    const auto* sent = model.get();
    Fixture f (std::move (model));

    f.turn ("darker");
    hz = 2000;
    const auto& second = f.turn ("darker still");
    REQUIRE (second.changes.size() == 1);
    CHECK (second.changes[0].from == 4000.0);
    CHECK (sent->requests.back().dump().find ("The user accepted it.") != std::string::npos);

    f.chat->reject(); // only the second
    CHECK (f.patch().state().value ("filter.cutoff_hz") == Catch::Approx (4000.0));

    REQUIRE (f.chat->startNewChat());
    f.turn ("fresh");
    CHECK (sent->requests.back().dump().find ("darker still") == std::string::npos);
}

TEST_CASE ("accepted turns are undone newest first, and the model is told (PAT-05)", "[engine][chat]")
{
    double hz = 4000;
    auto model = std::make_unique<test::ScriptedModel> (
        [&hz] (const Results& results, int) { return results.empty() ? setsCutoff (hz) : Says { "Done." }; });
    const auto* sent = model.get();
    Fixture f (std::move (model));
    using State = engine::ChatWorker::Turn::State;

    CHECK_FALSE (f.chat->canUndo());
    f.turn ("darker");
    CHECK_FALSE (f.chat->canUndo()); // undecided: that is Reject's
    hz = 2000;
    f.turn ("darker still"); // accepts the first
    f.chat->accept();
    REQUIRE (f.chat->canUndo());

    f.knob ("fx.drive").setValueNotifyingHost (0.5f); // the user's own, since
    f.chat->undo();
    CHECK (f.hostCutoff() == Catch::Approx (4000.0).margin (0.1));
    CHECK (f.chat->turns()[1].state == State::undone);
    CHECK (f.chat->turns()[0].state == State::accepted);
    REQUIRE (f.chat->canUndo());
    f.chat->undo();
    CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));
    CHECK (f.chat->turns()[0].state == State::undone);
    CHECK (f.patch().state().value ("fx.drive") == Catch::Approx (0.5));

    CHECK_FALSE (f.chat->canUndo());
    f.chat->undo(); // does nothing
    CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));

    f.turn ("something else");
    CHECK_THAT (sent->requests.back().dump(), ContainsSubstring ("no longer has: filter.cutoff_hz 8000"));
    f.chat->reject();
    f.turn ("and again"); // told once: the second time it is only in the history
    const auto messages = sent->requests.back()["messages"];
    std::string prompt;
    for (const auto& m : messages)
        if (m["role"] == "user" && m["content"].is_string())
            prompt = m["content"].get<std::string>();
    CHECK_THAT (prompt, ContainsSubstring ("and again") && ! ContainsSubstring ("no longer has"));
}

TEST_CASE ("every result lands in History and loads back exactly (LIB-01, LIB-02)", "[engine][chat][history]")
{
    using Decision = engine::History::Decision;
    double hz = 0;
    auto model = std::make_unique<test::ScriptedModel> (
        [&hz] (const Results& results, int)
        {
            if (! results.empty() || hz < 1)
                return Says { "Done." };
            auto says = setsCutoff (hz);
            says.calls.push_back (
                { "add_modulation", { { "source", "lfo1" }, { "target", "osc1.wt_pos" }, { "amount", hz / 10000 } } });
            return says;
        });
    const auto* sent = model.get();
    Fixture f (std::move (model));
    const auto& entries = f.chat->getHistory().entries();

    f.turn ("just a question"); // no sound, no entry
    CHECK (entries.empty());

    std::vector<patch::PatchState> sounds;
    for (int i = 1; i <= 10; ++i)
    {
        hz = 500.0 * i;
        f.turn ("sound " + juce::String (i));
        sounds.push_back (f.patch().state());
        if (i == 5)
            f.chat->reject();
    }
    REQUIRE (entries.size() == 10);
    CHECK (entries[2].prompt == "sound 3");
    CHECK (entries[2].model == "test-model");
    CHECK (entries[2].changes.size() == 2);
    CHECK (entries[3].decision == Decision::accepted);
    CHECK (entries[4].decision == Decision::rejected);
    CHECK (entries[9].decision == Decision::waiting);

    REQUIRE (f.chat->loadResult (entries[2].id));
    CHECK (f.patch().state() == sounds[2]);
    CHECK (f.hostCutoff() == Catch::Approx (1500.0).margin (0.1));
    CHECK (entries[9].decision == Decision::accepted); // as by a new prompt
    CHECK (entries.size() == 10);                      // a load is no new result

    SECTION ("a rejected one too, and with the chat off")
    {
        f.chat->setOn (false);
        REQUIRE (f.chat->loadResult (entries[4].id));
        CHECK (f.patch().state() == sounds[4]);
    }
    SECTION ("a load is one undo step, then the turn before it is next")
    {
        REQUIRE (f.chat->canUndo());
        f.chat->undo();
        CHECK (f.patch().state() == sounds[9]);
        f.chat->undo();
        CHECK (f.patch().state() == sounds[8]);
        CHECK (entries[9].decision == Decision::undone);
    }
    SECTION ("loading what plays already leaves no step")
    {
        const auto step = f.patch().newestStep();
        CHECK (f.chat->loadResult (entries[2].id));
        CHECK (f.patch().newestStep() == step);
    }
    SECTION ("the model is told")
    {
        hz = 0;
        f.turn ("a bit wider");
        CHECK_THAT (sent->requests.back().dump(), ContainsSubstring ("loaded the sound you had made for"));
    }
    SECTION ("it outlives a new chat and a loaded project")
    {
        REQUIRE (f.chat->startNewChat());
        REQUIRE (f.processor.getPatchBinding().loadPresetJson (patch::toPresetJson (patch::PatchState())).ok());
        REQUIRE (entries.size() == 10);
        REQUIRE (f.chat->loadResult (entries[0].id));
        CHECK (f.patch().state() == sounds[0]);
    }
    CHECK_FALSE (f.chat->loadResult (999));
}

TEST_CASE ("a result is saved with its prompt, model, measurements, tags, parent and preview (LIB-03)",
           "[engine][chat][history][storage]")
{
    struct TemporaryFolder
    {
        juce::File parent = juce::File::createTempFile ("synombie-save");
        ~TemporaryFolder() { parent.deleteRecursively(); }
    } const temp;
    const storage::PresetLibrary library (temp.parent.getChildFile ("Library"));
    engine::SynthProcessor processor;
    auto disk = std::make_shared<storage::IoWorker>();
    auto& binding = processor.getPatchBinding();
    std::string soundName; // what the model calls its sound; empty: it does not name it
    auto chat = std::make_unique<engine::ChatWorker> (binding,
                                                      std::make_unique<test::ScriptedModel> (
                                                          [&soundName] (const Results& results, int turn)
                                                          {
                                                              if (! results.empty())
                                                                  return Says { "Done." };
                                                              auto says = setsCutoff (400.0 + turn);
                                                              if (! soundName.empty())
                                                                  says.calls.push_back (
                                                                      { "name_sound", { { "name", soundName } } });
                                                              return says;
                                                          }),
                                                      library, test::settingsWithChat(), nullptr, disk);
    const auto turn = [&chat] (const juce::String& prompt)
    {
        REQUIRE (chat->send ("ollama", "http://localhost:11434/v1", "test-model", prompt, {}));
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (chat->isBusy() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE_FALSE (chat->isBusy());
        return chat->getHistory().entries().back().id;
    };
    std::optional<engine::SavedResult> saved;
    const auto save = [&] (std::uint64_t id)
    {
        saved.reset();
        REQUIRE (chat->saveResult (id, [&saved] (const engine::SavedResult& s) { saved = s; }));
        CHECK_FALSE (chat->saveResult (id, {})); // on its way already
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (! saved && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE (saved.has_value());
        INFO (saved->error);
        REQUIRE (saved->error.empty());

        // The taste is written to the preset after it is saved: until then its info.json may be on
        // the way to being replaced, which Windows does not let anyone read.
        std::promise<void> written;
        disk->post ([&written] { written.set_value(); });
        written.get_future().wait();
        return library.load (saved->name);
    };

    const auto id = turn ("dark bass with key sk-abcdefghijklmnop1234567890");
    const auto sound = binding.patch().state();
    const auto live = binding.toPresetJson();
    const auto loaded = save (id);
    CHECK (saved->name == "dark bass with key ***");
    CHECK (loaded.state.values == sound.values);
    CHECK (loaded.state.mods == sound.mods);
    CHECK (binding.toPresetJson() == live); // saving is no edit
    CHECK (chat->isUndecided());
    CHECK (chat->getHistory().find (id)->savedAs == "dark bass with key ***");
    CHECK_FALSE (chat->saveResult (id, {}));
    CHECK_FALSE (chat->saveResult (999, {}));

    const auto folder = library.list().at (0).folder;
    const auto info = Json::parse (folder.getChildFile ("info.json").loadFileAsString().toStdString());
    CHECK (info["prompt"] == "dark bass with key ***");
    CHECK (info["provider"] == "ollama");
    CHECK (info["model"] == "test-model");
    CHECK (info["measurements"].contains ("centroid_hz"));
    CHECK (info["parent"].is_null());
    CHECK (info.contains ("created"));
    const auto tags = library.list().at (0).tags;
    CHECK (std::count (tags.begin(), tags.end(), "bass") == 1);
    CHECK (std::count (tags.begin(), tags.end(), "dark") == 1);

    juce::OggVorbisAudioFormat ogg;
    const std::unique_ptr<juce::AudioFormatReader> reader (
        ogg.createReaderFor (folder.getChildFile ("preview.ogg").createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    CHECK (reader->numChannels == 2);
    CHECK (static_cast<double> (reader->lengthInSamples) / reader->sampleRate == Catch::Approx (4.0).margin (0.05));
    juce::AudioBuffer<float> heard (2, static_cast<int> (reader->lengthInSamples));
    REQUIRE (reader->read (&heard, 0, heard.getNumSamples(), 0, true, true));
    CHECK (heard.getMagnitude (0, heard.getNumSamples()) > 0.05f);
    CHECK (heard.getMagnitude (0, heard.getNumSamples()) <= 1.0f);

    SECTION ("a name that is taken gets a number, and a sound made from a preset names it as its parent")
    {
        auto preset = patch::PatchState();
        preset.meta = { { "name", "Darker" }, { "tags", Json::array() } };
        REQUIRE (library.save (preset, Json::object()).error.empty());
        chat->accept();
        binding.edit (
            [&] (patch::Patch& p)
            {
                p.replace (preset);
                return true;
            });
        save (turn ("darker"));
        CHECK (saved->name == "darker 2");
        for (const auto& entry : library.list())
            if (entry.name == "darker 2")
                CHECK (Json::parse (entry.folder.getChildFile ("info.json").loadFileAsString().toStdString())["parent"]
                       == "Darker");
    }
    SECTION ("a sound the AI named is saved under that name, its parent still the preset (SND-06)")
    {
        auto preset = patch::PatchState();
        preset.meta = { { "name", "Darker" }, { "tags", Json::array() } };
        chat->accept();
        binding.edit (
            [&] (patch::Patch& p)
            {
                p.replace (preset);
                return true;
            });
        soundName = "Ice";
        save (turn ("colder"));
        CHECK (saved->name == "Ice");
        CHECK (Json::parse (saved->folder.getChildFile ("info.json").loadFileAsString().toStdString())["parent"]
               == "Darker");
    }
    SECTION ("a preset is listed and loaded back as one undo step, with the chat off too (LIB-04, LIB-08)")
    {
        const auto wait = [] (const bool& done)
        {
            const auto until = std::chrono::steady_clock::now() + 20s;
            while (! done && std::chrono::steady_clock::now() < until)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            REQUIRE (done);
        };
        turn ("something else"); // accepts the first
        chat->accept();
        chat->setOn (false);
        const auto before = binding.patch().state();

        engine::ChatWorker::Presets listed;
        bool done = false;
        chat->listPresets (
            [&] (const engine::ChatWorker::Presets& presets)
            {
                listed = presets;
                done = true;
            });
        wait (done);
        REQUIRE (listed.size() == 1);

        std::string error;
        const auto load = [&]
        {
            done = false;
            chat->loadPreset (listed[0],
                              [&] (const engine::LoadedFromLibrary& result)
                              {
                                  error = result.error;
                                  done = true;
                              });
            wait (done);
        };
        load();
        CHECK (error.empty());
        CHECK (binding.patch().state() == loaded.state);
        REQUIRE (chat->canUndo());
        chat->undo();
        CHECK (binding.patch().state() == before);

        REQUIRE (listed[0].folder.getChildFile ("preset.json").deleteFile());
        load();
        CHECK_THAT (error, ContainsSubstring ("no longer in the library"));
        CHECK (binding.patch().state() == before);
    }
    SECTION ("closing the synth during a save finishes it")
    {
        const auto next = turn ("an unusually long description of a sound that goes on and on");
        bool told = false;
        REQUIRE (chat->saveResult (next, [&told] (const engine::SavedResult&) { told = true; }));
        disk.reset(); // as in a host that closes its last one: the worker goes with the chat
        chat.reset(); // waits for its disk worker
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        CHECK_FALSE (told);
        CHECK (library.load ("an unusually long description of a sound").ok());
    }
    SECTION ("a library that cannot be written says so, and the result can be saved again")
    {
        engine::History::Entry entry;
        entry.prompt = "x";
        const auto file = temp.parent.getChildFile ("a file");
        REQUIRE (file.replaceWithText ("not a folder"));
        CHECK_FALSE (engine::saveToLibrary (storage::PresetLibrary (file), entry).error.empty());
    }
}

TEST_CASE ("nothing loads while a turn runs", "[engine][chat][history]")
{
    int turns = 0;
    Fixture f (
        [&turns] (const Results& results, int)
        {
            if (! results.empty())
                return Says { "Done." };
            if (++turns > 1)
                std::this_thread::sleep_for (300ms);
            return setsCutoff (900);
        });
    f.turn ("darker");
    const auto id = f.chat->getHistory().entries()[0].id;
    f.chat->reject();
    REQUIRE (f.send ("again"));
    CHECK_FALSE (f.chat->loadResult (id));
    f.waitForReply();
    CHECK (f.chat->loadResult (id));
}

TEST_CASE ("History keeps the newest 200", "[engine][history]")
{
    engine::History history;
    for (std::size_t i = 0; i < engine::History::maxEntries + 5; ++i)
        history.add ({});
    CHECK (history.entries().size() == engine::History::maxEntries);
    CHECK (history.find (5) == nullptr);
    REQUIRE (history.find (6) != nullptr);
    CHECK (history.entries().back().id == engine::History::maxEntries + 5);
}

TEST_CASE ("a saved result outlasts older unsaved ones in History", "[engine][history]")
{
    engine::History history;
    const auto saved = history.add ({});
    history.find (saved)->saving = engine::History::Entry::Saving::done;
    for (std::size_t i = 0; i < engine::History::maxEntries; ++i)
        history.add ({});
    CHECK (history.entries().size() == engine::History::maxEntries);
    REQUIRE (history.find (saved) != nullptr);
    CHECK (history.find (saved + 1) == nullptr);
}

TEST_CASE ("undo takes back the chat's own turn and nothing made since", "[engine][chat][mcp]")
{
    Fixture f ([] (const Results& results, int) { return results.empty() ? setsCutoff (900) : Says { "Done." }; });
    auto& binding = f.processor.getPatchBinding();
    engine::McpTools agentTools (binding);
    const auto* drive = R"({"changes":[{"id":"fx.drive","value":0.3}]})";
    f.turn ("darker");
    f.chat->accept();
    REQUIRE (f.chat->canUndo());

    SECTION ("an agent's edit comes first, until the agent undoes it")
    {
        REQUIRE_FALSE (agentTools.call ("set_params", drive).isError);
        CHECK_FALSE (f.chat->canUndo());
        REQUIRE_FALSE (agentTools.call ("undo", "{}").isError);
        CHECK (f.chat->canUndo());
    }
    SECTION ("a route added by hand is not lost")
    {
        REQUIRE (binding.addModulation ("lfo1", "fx.drive", 0.2).ok());
        CHECK_FALSE (f.chat->canUndo());
        f.chat->undo();
        CHECK (f.patch().state().mods.size() == 1);
        REQUIRE (binding.removeModulation ("lfo1", "fx.drive").ok());
        CHECK (f.chat->canUndo());
    }
    SECTION ("a shape drawn by hand is not lost")
    {
        binding.edit ([] (patch::Patch& model)
                      { return model.setLfoPoints ("lfo1", nlohmann::json::parse ("[[0, 1], [1, 0]]")); });
        CHECK_FALSE (f.chat->canUndo());
        f.chat->undo();
        CHECK (f.patch().state().lfoPoints.size() == 1);
    }
    SECTION ("a loaded project has no turns to undo, whatever is edited in it")
    {
        REQUIRE (binding.loadPresetJson (patch::toPresetJson (patch::PatchState())).ok());
        CHECK_FALSE (f.chat->canUndo());
        REQUIRE_FALSE (agentTools.call ("set_params", drive).isError);
        CHECK_FALSE (f.chat->canUndo());
    }
    SECTION ("a new chat keeps the sound")
    {
        REQUIRE (f.chat->startNewChat());
        CHECK_FALSE (f.chat->canUndo());
        CHECK (f.hostCutoff() == Catch::Approx (900.0).margin (0.1));
    }
}

TEST_CASE ("an agent cannot edit, load or undo while a chat turn is undecided", "[engine][chat][mcp]")
{
    Fixture f ([] (const Results& results, int) { return results.empty() ? setsCutoff (900) : Says { "Done." }; });
    engine::McpTools agentTools (f.processor.getPatchBinding());
    const auto* drive = R"({"changes":[{"id":"fx.drive","value":0.3}]})";
    REQUIRE_FALSE (agentTools.call ("set_params", drive).isError);

    f.turn ("darker");
    const auto during = f.patch().state();
    for (const auto& [name, arguments] :
         { std::pair { "set_params", R"({"changes":[{"id":"fx.drive","value":0.9}]})" }, std::pair { "undo", "{}" } })
    {
        const auto refused = agentTools.call (name, arguments);
        CHECK (refused.isError);
        CHECK_THAT (refused.text, ContainsSubstring ("not accepted"));
    }
    CHECK_FALSE (agentTools.call ("get_patch", "{}").isError); // looking is fine
    CHECK (f.patch().state() == during);
    CHECK (f.chat->isUndecided());

    f.chat->reject();
    CHECK_FALSE (agentTools.call ("undo", "{}").isError); // its own edit is still the newest step
}

TEST_CASE ("a failed turn leaves the patch as it was (CHT-05)", "[engine][chat]")
{
    /** The model's first call goes through; then the network is gone. */
    struct Fails final : agent::IHttpClient
    {
        agent::HttpResponse post (const agent::HttpRequest& request) override
        {
            return sent++ == 0 ? model.post (request) : agent::HttpResponse {};
        }
        void cancel() override {}
        test::ScriptedModel model { [] (const Results&, int) { return setsCutoff (900); } };
        int sent = 0;
    };
    Fixture f (std::make_unique<Fails>());
    const auto start = f.patch().state();

    const auto& reply = f.turn ("darker");
    CHECK_FALSE (reply.ok);
    CHECK_THAT (reply.note.toStdString(), ContainsSubstring ("Could not reach"));
    CHECK (reply.changes.empty());
    CHECK (f.patch().state() == start);
    CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));
    CHECK_FALSE (f.chat->isUndecided());
}

TEST_CASE ("cancel ends a turn waiting for its provider, and the next one runs", "[engine][chat]")
{
    /** The first request hangs until cancelled; later ones are answered. */
    struct HangsFirst final : agent::IHttpClient
    {
        agent::HttpResponse post (const agent::HttpRequest& request) override
        {
            return sent++ == 0 ? slow.post (request) : model.post (request);
        }
        void cancel() override { slow.cancel(); }
        test::FakeHttpClient slow { {}, 30s };
        test::ScriptedModel model { [] (const Results&, int) { return Says { "Here." }; } };
        int sent = 0;
    };
    Fixture f (std::make_unique<HangsFirst>());

    const auto started = std::chrono::steady_clock::now();
    REQUIRE (f.send ("hi"));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    f.chat->cancel();
    const auto& reply = f.waitForReply();
    CHECK (std::chrono::steady_clock::now() - started < 2s);
    CHECK_FALSE (reply.ok);
    CHECK (reply.note == "Cancelled.");

    CHECK (f.turn ("again").text == "Here.");
}

TEST_CASE ("closing during a turn neither hangs nor crashes, and drops the reply", "[engine][chat]")
{
    SECTION ("while the provider is asked")
    {
        Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse {}, 30s));
        REQUIRE (f.send ("hi"));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        const auto closing = std::chrono::steady_clock::now();
        f.chat.reset();
        CHECK (std::chrono::steady_clock::now() - closing < 1s);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_FALSE (f.reply.has_value());
    }
    SECTION ("while the turn waits for the message thread")
    {
        Fixture f (darkerWithWobble);
        REQUIRE (f.send ("hi"));
        std::this_thread::sleep_for (100ms); // the message loop stands still, so the turn waits to begin

        const auto closing = std::chrono::steady_clock::now();
        f.chat.reset();
        CHECK (std::chrono::steady_clock::now() - closing < 1s);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_FALSE (f.reply.has_value());
        CHECK_FALSE (f.patch().inTransaction());
    }
}

TEST_CASE ("a project loaded during a turn is not edited by the rest of it", "[engine][chat]")
{
    engine::SynthProcessor* instance = nullptr;
    std::string told;
    Fixture f (
        [&] (const Results& results, int step) -> Says
        {
            if (step == 0)
                return setsCutoff (900);
            if (step == 1)
            {
                // The host puts a project back between two tool calls.
                juce::WaitableEvent loaded;
                juce::MessageManager::callAsync (
                    [&]
                    {
                        const std::string preset = patch::toPresetJson (patch::PatchState());
                        instance->setStateInformation (preset.data(), static_cast<int> (preset.size()));
                        loaded.signal();
                    });
                loaded.wait (5000);
                return setsCutoff (500);
            }
            told = results.back().text;
            return { "Stopped." };
        });
    instance = &f.processor;

    const auto& reply = f.turn ("darker");
    CHECK_THAT (told, ContainsSubstring ("reloaded"));
    CHECK (reply.changes.empty());
    CHECK (f.patch().state().value ("filter.cutoff_hz") == Catch::Approx (8000.0));
}

TEST_CASE ("a turn names its sound, and Reject and Undo bring the old name back (SND-06)", "[engine][chat][name]")
{
    Fixture f (
        [] (const Results& results, int)
        {
            if (! results.empty())
                return Says { "Done." };
            auto says = setsCutoff (900);
            says.calls.push_back ({ "name_sound", { { "name", "Midnight Reese" } } });
            return says;
        });
    const auto name = [&f] { return patch::nameOf (f.patch().state()); };

    f.turn ("a dark reese");
    CHECK (f.chat->isUndecided());
    CHECK (name() == "Midnight Reese");

    engine::McpTools agent (f.processor.getPatchBinding());
    CHECK (agent.call ("name_sound", R"({"name":"Someone Else's"})").isError);
    CHECK (name() == "Midnight Reese");

    f.chat->accept();
    CHECK (name() == "Midnight Reese");
    f.chat->undo();
    CHECK (name().empty());

    f.turn ("again");
    CHECK (name() == "Midnight Reese");
    f.chat->reject();
    CHECK (name().empty());
}
